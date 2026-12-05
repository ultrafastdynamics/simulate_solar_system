#include "body_history.hpp"
#include <algorithm>
#include <cassert>
#include <iterator>
#include <limits>
#include <set>
#include <utility>

BodyTrack::BodyTrack(const Object& body, int frame, int number)
    : starting_value(body), first_frame(frame), number(number)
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
    const auto next = definitions.upper_bound(frame);
    return next == definitions.begin() ? starting_value : std::prev(next)->second;
}

void BodyTrack::applyEdit(int frame, const Object& value)
{
    const int i = frame - first_frame;
    if(x.at(i) != value.getX() || y.at(i) != value.getY())
    {
        // Leave a break between the calculated orbit and a manually moved body.
        const double gap = std::numeric_limits<double>::quiet_NaN();
        trail_breaks.push_back(trail_x.size());
        trail_x.insert(trail_x.end(), {gap, value.getX()});
        trail_y.insert(trail_y.end(), {gap, value.getY()});
        trail_ends.at(i) = trail_x.size();
    }
    x.at(i) = value.getX();
    y.at(i) = value.getY();
    vx.at(i) = value.getVx();
    vy.at(i) = value.getVy();
    if(frame == 0)
    {
        starting_value = value; // Tuning day zero sets the initial conditions for the next run.
        return;
    }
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
    trail_breaks.erase(std::lower_bound(trail_breaks.begin(), trail_breaks.end(), trail_end), trail_breaks.end());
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
    viewing_reset_ = false;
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
    viewing_reset_ = false;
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
    if(index_ != 0)
        viewing_reset_ = false;
}

void BodyHistory::showLatest()
{
    changes_.clear();
    draft_.reset();
    index_ = lastIndex();
    viewing_reset_ = false;
}

void BodyHistory::rewindToStart()
{
    if(frames_.empty())
        return;

    // Scrolling alone doesn't change the roster. Include additions and removals
    // staged in the object list if the user resets before pressing Continue.
    const auto& latest = frames_.back().roster;
    const auto& bodies = (draft_ || viewing_reset_) ? roster() : latest;
    std::vector<BodyRow> initial;
    initial.reserve(bodies->size());
    std::set<std::pair<double, double>> starting_positions;
    for(const auto& body : *bodies)
    {
        const Object* start = &body->starting_value;
        if(draft_)
        {
            // A paused edit can create a temporary track for a later-born body at day zero.
            // Use its saved creation values when it already exists on the timeline.
            const auto saved = std::find_if(latest->begin(), latest->end(), [&](const auto& track) {
                return track->number == body->number;
            });
            if(saved != latest->end())
                start = &(*saved)->starting_value;
        }
        // Bodies created at different times can share a starting position. Keep the first.
        if(starting_positions.emplace(start->getX(), start->getY()).second)
            initial.push_back({body->number, *start});
    }

    index_ = 0;
    viewing_reset_ = true;
    stage(initial); // Preserve later frames until Continue commits the new start.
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

BodyHistory::SavedFrame BodyHistory::saveFrame() const
{
    SavedFrame saved{index_, sweptArea(), roster(), {}};
    for(const auto& track : *saved.roster)
    {
        const int i = index_ - track->first_frame;
        const int begin = i ? track->trail_ends.at(i - 1) : 0;
        const int end = track->trail_ends.at(i);
        const auto* edit = pendingValue(track->number);
        SavedFrame::Sample sample{edit ? *edit : track->objectAt(index_), {track->x.at(i), track->y.at(i)}, {}, {}, {}};
        sample.trail_x.assign(track->trail_x.begin() + begin, track->trail_x.begin() + end);
        sample.trail_y.assign(track->trail_y.begin() + begin, track->trail_y.begin() + end);
        sample.trail_breaks.assign(std::lower_bound(track->trail_breaks.begin(), track->trail_breaks.end(), begin),
                                   std::lower_bound(track->trail_breaks.begin(), track->trail_breaks.end(), end));
        saved.samples.push_back(std::move(sample));
    }
    return saved;
}

void BodyHistory::restoreFrame(const SavedFrame& saved)
{
    assert(saved.index >= 0 && saved.index <= lastIndex());
    showLatest();
    seek(saved.index);
    commit(); // Discard the trajectory calculated after the drop.
    frames_.back().roster = saved.roster;
    frames_.back().swept_area = saved.swept_area;
    for(size_t i = 0; i < saved.samples.size(); ++i)
    {
        auto& track = *saved.roster->at(i);
        const auto& sample = saved.samples[i];
        track.truncate(index_ - 1);
        track.trail_x.insert(track.trail_x.end(), sample.trail_x.begin(), sample.trail_x.end());
        track.trail_y.insert(track.trail_y.end(), sample.trail_y.begin(), sample.trail_y.end());
        track.trail_breaks.insert(track.trail_breaks.end(), sample.trail_breaks.begin(), sample.trail_breaks.end());
        track.append(sample.recorded_position.x_, sample.recorded_position.y_, sample.value.getVx(), sample.value.getVy());
        track.applyEdit(index_, sample.value); // Includes any paused edits made before this drag.
        next_number_ = std::max(next_number_, track.number + 1);
    }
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

double BodyHistory::sweptArea() const
{
    const auto& frame = frames_.at(index_);
    // The swept area belongs to the first two bodies in this frame.
    if(draft_ && (draft_->size() < 2 || frame.roster->size() < 2 ||
                  (*draft_)[0] != (*frame.roster)[0] || (*draft_)[1] != (*frame.roster)[1]))
        return 0.;
    return frame.swept_area;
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
    frame.swept_area = sweptArea();
    for(const auto& track : *kept)
        if(const auto* change = pendingValue(track->number))
            track->applyEdit(index_, *change);
    viewing_reset_ = false;
    frame.roster = kept;
    changes_.clear();
    draft_.reset();
    frames_.resize(index_ + 1);
    times_.resize(index_ + 1);
}
