#pragma once

#include <cstdint>
#include <vector>
#include "engine/telemetry/FrameStore.hpp"

namespace Lens::Internal {

    // Turns "these subjects are kept this frame" into changes, so that a record topic stores what changed and not the whole state every frame. During a frame the topic says, for each subject it keeps,
    // `observe(fields)`. When the frame ends, `finishFrame` compares with the frame before and stores Entered (new), Left (gone) and Changed (the numbers differ); on a snapshot frame it stores every subject
    // as a Snapshot instead, so a reader can start from the oldest snapshot it has and replay the changes after it. Both sets are sorted by subject and reserved once (maxSubjects), so nothing allocates.
    class RecordTracker {
    public:
        // A topic that keeps more subjects than this in one frame drops the extra ones (counted in droppedSubjects()).
        static constexpr size_t maxSubjects = 1024;

        RecordTracker();

        // A frame starts: the subjects of this frame are none yet.
        void beginFrame() { current_.clear(); }
        // A subject is kept this frame. The same subject twice keeps the last one. Returns false when the set is full.
        bool observe(const RecordFields& fields);
        // The frame ends: the changes (or the snapshot) go to the store, and this frame becomes the one the next is compared with.
        void finishFrame(uint32_t topic, bool snapshot, FrameStore& store);
        // Forget the frame before (the topic was off): the next frame stores every subject as Entered.
        void reset() { previous_.clear(); }

        [[nodiscard]] uint64_t droppedSubjects() const { return dropped_; }
        [[nodiscard]] size_t subjectCount() const { return current_.size(); }

    private:
        std::vector<RecordFields> current_;  // sorted by subject
        std::vector<RecordFields> previous_; // sorted by subject
        uint64_t dropped_{0};
    };

} // Lens::Internal
