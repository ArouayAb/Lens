#include "engine/telemetry/RecordTracker.hpp"

#include <algorithm>

namespace Lens::Internal {

    namespace {

        bool subjectBefore(const RecordFields& a, uint64_t subject)
        {
            return a.subject < subject;
        }

    } // namespace

    RecordTracker::RecordTracker()
    {
        current_.reserve(maxSubjects);
        previous_.reserve(maxSubjects);
    }

    bool RecordTracker::observe(const RecordFields& fields)
    {
        const auto place = std::lower_bound(current_.begin(), current_.end(), fields.subject, subjectBefore);
        if (place != current_.end() && place->subject == fields.subject) {
            *place = fields;
            return true;
        }
        if (current_.size() >= maxSubjects) {
            ++dropped_;
            return false;
        }
        current_.insert(place, fields);
        return true;
    }

    void RecordTracker::finishFrame(uint32_t topic, bool snapshot, FrameStore& store)
    {
        if (snapshot) {
            for (const RecordFields& now : current_) store.addRecord(topic, RecordChange::Snapshot, now);
        } else {
            // Walk both sorted sets together: a subject only in `current_` entered, only in `previous_` left, in both with other numbers changed.
            size_t now = 0;
            size_t before = 0;
            while (now < current_.size() || before < previous_.size()) {
                const bool onlyNow = before == previous_.size() || (now < current_.size() && current_[now].subject < previous_[before].subject);
                const bool onlyBefore = now == current_.size() || (before < previous_.size() && previous_[before].subject < current_[now].subject);
                if (onlyNow) {
                    store.addRecord(topic, RecordChange::Entered, current_[now++]);
                } else if (onlyBefore) {
                    store.addRecord(topic, RecordChange::Left, previous_[before++]);
                } else {
                    if (!(current_[now] == previous_[before])) store.addRecord(topic, RecordChange::Changed, current_[now]);
                    ++now;
                    ++before;
                }
            }
        }
        previous_.swap(current_);
    }

} // Lens::Internal
