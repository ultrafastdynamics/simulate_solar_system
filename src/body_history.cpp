#include "body_history.hpp"
#include <algorithm>
#include <cassert>
#include <iterator>
#include <limits>

BodyTrack::BodyTrack(const Object& body, int frame, int number)
    : definitions{{frame, body}}, first_frame(frame), number(number)
{
    trail_x.push_back(body.getX());
    trail_y.push_back(body.getY());
    append(body.getX(), body.getY(), body.getVx(), body.getVy());
}

void BodyTrack::append(double px, double py, double vel_x, double vel_y)
{
    x.push_back(px);
    y.push_back(py);
    vx.push_back(vel_x);
    vy.push_back(vel_y);
    trail_ends.push_back(trail_x.size());
}

Object BodyTrack::objectAt(int frame) const
{
    const int i = frame - first_frame;
    Object result = definitionAt(frame);
    result.setPosition({x.at(i), y.at(i)});
    result.setVelocity({vx.at(i), vy.at(i)});
    return result;
}

const Object& BodyTrack::definitionAt(int frame) const
{
    return std::prev(definitions.upper_bound(frame))->second;
}

void BodyTrack::applyEdit(int frame, const Object& value)
{
    const int i = frame - first_frame;
    if(x.at(i) != value.getX() || y.at(i) != value.getY())
    {
        // Leave a break between the calculated orbit and a manually moved body.
        const double gap = std::numeric_limits<double>::quiet_NaN();
        trail_x.insert(trail_x.end(), {gap, value.getX()});
        trail_y.insert(trail_y.end(), {gap, value.getY()});
        trail_ends.at(i) = trail_x.size();
    }
    x.at(i) = value.getX();
    y.at(i) = value.getY();
    vx.at(i) = value.getVx();
    vy.at(i) = value.getVy();
    const auto& previous = definitionAt(frame);
    if(value.getName() != previous.getName() || value.getMass() != previous.getMass())
        definitions.insert_or_assign(frame, value);
}

void BodyTrack::truncate(int frame)
{
    definitions.erase(definitions.upper_bound(frame), definitions.end());
    const int keep = frame - first_frame + 1;
    const int trail_end = keep ? trail_ends.at(keep - 1) : 0;
    x.resize(keep);
    y.resize(keep);
    vx.resize(keep);
    vy.resize(keep);
    trail_ends.resize(keep);
    trail_x.resize(trail_end);
    trail_y.resize(trail_end);
}

void BodyHistory::reset(const std::vector<Object>& objects)
{
    next_number_ = 0;
    auto bodies = std::make_shared<Bodies>();
    for(const auto& object : objects)
        bodies->push_back(std::make_shared<BodyTrack>(object, 0, next_number_++));
    frames_ = {{0., 0., bodies}};
    times_ = {0.};
    index_ = 0;
    changes_.clear();
    draft_.reset();
}

void BodyHistory::append(const std::vector<double>& state, const std::vector<double>& trajectory)
{
    assert(index_ >= 0 && !inPast() && !hasEdits());
    const auto bodies = roster();
    const size_t n = bodies->size();
    assert(n ? trajectory.size() % (2 * n) == 0 : trajectory.empty());
    assert(state.size() == 2 + 4 * n);
    for(size_t i = 0; i < n; ++i)
    {
        auto& track = *bodies->at(i);
        for(size_t j = 2*i; j < trajectory.size(); j += 2*n)
        {
            track.trail_x.push_back(trajectory[j]);
            track.trail_y.push_back(trajectory[j + 1]);
        }
        const size_t k = 2 + 4*i;
        track.append(state[k], state[k+1], state[k+2], state[k+3]);
    }
    frames_.push_back({state[0], state[1], bodies});
    times_.push_back(state[0] / 86400.);
    ++index_;
}

std::vector<Object> BodyHistory::objects() const
{
    std::vector<Object> result;
    for(const auto& track : *roster())
    {
        const auto* changed = pendingValue(track->number);
        result.push_back(changed ? *changed : track->objectAt(index_));
    }
    return result;
}

void BodyHistory::seek(int frame)
{
    assert(!hasEdits());
    index_ = std::clamp(frame, 0, lastIndex());
}

void BodyHistory::showLatest()
{
    changes_.clear();
    draft_.reset();
    index_ = lastIndex();
}

void BodyHistory::add(const Object& object)
{
    auto bodies = std::make_shared<Bodies>(*roster());
    bodies->push_back(std::make_shared<BodyTrack>(object, index_, next_number_++));
    draft_ = bodies;
}

void BodyHistory::remove(int row)
{
    auto bodies = std::make_shared<Bodies>(*roster());
    changes_.erase(bodies->at(row)->number);
    bodies->erase(bodies->begin() + row);
    draft_ = *bodies == *frames_.at(index_).roster ? nullptr : bodies;
}

const Object* BodyHistory::pendingValue(int number) const
{
    auto it = changes_.find(number);
    return it == changes_.end() ? nullptr : &it->second;
}

void BodyHistory::stage(const std::vector<BodyRow>& rows)
{
    const auto& original = frames_.at(index_).roster;
    auto bodies = std::make_shared<Bodies>();
    changes_.clear();
    for(const auto& row : rows)
    {
        auto it = std::find_if(original->begin(), original->end(), [&](const auto& track) {
            return track->number == row.number;
        });
        if(it == original->end())
        {
            bodies->push_back(std::make_shared<BodyTrack>(row.value, index_, row.number));
            continue;
        }
        bodies->push_back(*it);
        const auto before = (*it)->objectAt(index_);
        const auto& after = row.value;
        if(before.getName() != after.getName() || before.getMass() != after.getMass() ||
           before.getX() != after.getX() || before.getY() != after.getY() ||
           before.getVx() != after.getVx() || before.getVy() != after.getVy())
            changes_.emplace(row.number, after);
    }
    draft_ = *bodies == *original ? nullptr : bodies;
}

void BodyHistory::commit()
{
    auto& frame = frames_.at(index_);
    const auto kept = roster();
    // A deletion takes effect at this frame. Earlier samples remain available on rewind.
    for(const auto& track : *frame.roster)
    {
        const bool removed = draft_ && std::find(kept->begin(), kept->end(), track) == kept->end();
        track->truncate(removed ? index_ - 1 : index_);
    }
    // The swept area belongs to the first two bodies in this frame.
    if(draft_ && (kept->size() < 2 || frame.roster->size() < 2 ||
                  (*kept)[0] != (*frame.roster)[0] || (*kept)[1] != (*frame.roster)[1]))
        frame.swept_area = 0.;
    for(const auto& track : *kept)
        if(const auto* change = pendingValue(track->number))
            track->applyEdit(index_, *change);
    frame.roster = kept;
    changes_.clear();
    draft_.reset();
    frames_.resize(index_ + 1);
    times_.resize(index_ + 1);
}
