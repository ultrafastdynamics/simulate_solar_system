#pragma once

#include "object.hpp"
#include <map>
#include <memory>
#include <vector>

struct BodyRow
{
    int number;
    Object value;
};

// A track starts at the frame where a body was introduced. Its identity survives
// both row changes and rewinds, even if another body has the same name.
struct BodyTrack
{
    BodyTrack(const Object& body, int first_frame, int number);
    Object objectAt(int frame) const;
    void append(double x, double y, double vx, double vy);
    void truncate(int frame);

    void applyEdit(int frame, const Object& value);
    const Object& definitionAt(int frame) const;
    Object starting_value;
    std::map<int, Object> definitions; // name and mass can change at an edit
    const int first_frame;
    const int number;  // keeps the trail color stable when other bodies are removed
    std::vector<double> x, y, vx, vy;
    std::vector<double> trail_x, trail_y;
    std::vector<int> trail_ends;
    std::vector<int> trail_breaks; // Indices of gaps introduced by moving a body.
};

class BodyHistory
{
public:
    using Bodies = std::vector<std::shared_ptr<BodyTrack>>;
    // Consecutive frames share their body list until an edit changes membership.
    using Roster = std::shared_ptr<const Bodies>;

    // Older frames stay in the history. Only this frame can be overwritten by a drop.
    struct SavedFrame
    {
        struct Sample
        {
            Object value;
            Position recorded_position;
            std::vector<double> trail_x, trail_y;
            std::vector<int> trail_breaks;
        };
        int index;
        double swept_area;
        Roster roster;
        std::vector<Sample> samples;
    };
    SavedFrame saveFrame() const;
    void restoreFrame(const SavedFrame& saved);

    void reset(const std::vector<Object>& objects);
    void append(const std::vector<double>& state, const std::vector<double>& trajectory);
    void seek(int frame);
    void showLatest();
    void rewindToStart();
    void add(const Object& object);
    void remove(int row);
    void stage(const std::vector<BodyRow>& rows);
    int newBodyNumber() { return next_number_++; }
    const Object* pendingValue(int number) const;
    void commit();

    int index() const { return index_; }
    int lastIndex() const { return static_cast<int>(times_.size()) - 1; }
    bool inPast() const { return index_ < lastIndex(); }
    bool hasEdits() const { return bool(draft_) || !changes_.empty(); }
    const std::vector<double>& days() const { return times_; }
    double seconds() const { return frames_.at(index_).seconds; }
    double sweptArea() const;
    const Roster& roster() const { return draft_ ? draft_ : frames_.at(index_).roster; }
    std::vector<Object> objects() const;

private:
    struct Frame
    {
        double seconds, swept_area;
        Roster roster;
    };

    std::vector<Frame> frames_;
    std::vector<double> times_;
    int index_ = -1;
    bool viewing_reset_ = false; // Repeated resets use the editable day-zero roster.
    Roster draft_;
    std::map<int, Object> changes_;
    int next_number_ = 0;
};
