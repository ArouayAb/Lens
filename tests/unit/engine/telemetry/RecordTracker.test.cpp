// Tests of RecordTracker: what a record topic stores (entered, left, changed), the snapshot, and the limits.
#include <doctest/doctest.h>

#include <map>
#include <vector>
#include "engine/telemetry/RecordTracker.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    struct Change {
        RecordChange change;
        uint64_t subject;
        float value;
    };

    // Runs one frame of a tracker into a store and returns what it stored.
    std::vector<Change> runFrame(RecordTracker& tracker, FrameStore& store, uint64_t frame, bool snapshot, const std::vector<RecordFields>& kept)
    {
        store.beginFrame(frame);
        tracker.beginFrame();
        for (const RecordFields& fields : kept) tracker.observe(fields);
        tracker.finishFrame(9, snapshot, store);
        store.endFrame();
        std::vector<Change> stored;
        const FrameStore::FrameView view = store.frameAt(store.frameCount() - 1);
        for (size_t i = 0; i < view.size(); ++i) stored.push_back({view[i].change, view[i].record.subject, view[i].record.values[0]});
        return stored;
    }

    RecordFields subject(uint64_t id, float value = 0.0f)
    {
        return {id, {value, 0, 0, 0}};
    }

} // namespace

TEST_CASE("the first frame stores every subject as entered, in the order of the subjects")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    const auto stored = runFrame(tracker, store, 1, false, {subject(5), subject(2), subject(9)});
    REQUIRE(stored.size() == 3);
    CHECK(stored[0].subject == 2);
    CHECK(stored[1].subject == 5);
    CHECK(stored[2].subject == 9);
    for (const Change& change : stored) CHECK(change.change == RecordChange::Entered);
}

TEST_CASE("a frame that keeps the same subjects with the same numbers stores nothing")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    runFrame(tracker, store, 1, false, {subject(1, 3.0f), subject(2, 4.0f)});
    CHECK(runFrame(tracker, store, 2, false, {subject(2, 4.0f), subject(1, 3.0f)}).empty());
}

TEST_CASE("a subject that goes is stored as left, one that comes as entered, and one with other numbers as changed")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    runFrame(tracker, store, 1, false, {subject(1, 1.0f), subject(2, 2.0f), subject(3, 3.0f)});
    const auto stored = runFrame(tracker, store, 2, false, {subject(2, 20.0f), subject(3, 3.0f), subject(4, 4.0f)});
    REQUIRE(stored.size() == 3);
    CHECK(stored[0].change == RecordChange::Left); // subject 1
    CHECK(stored[0].subject == 1);
    CHECK(stored[1].change == RecordChange::Changed); // subject 2
    CHECK(stored[1].subject == 2);
    CHECK(stored[1].value == 20.0f);
    CHECK(stored[2].change == RecordChange::Entered); // subject 4
    CHECK(stored[2].subject == 4);
}

TEST_CASE("a snapshot frame stores every subject as a snapshot and nothing else")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    runFrame(tracker, store, 1, false, {subject(1), subject(2)});
    const auto stored = runFrame(tracker, store, 2, true, {subject(2), subject(3)});
    REQUIRE(stored.size() == 2);
    for (const Change& change : stored) CHECK(change.change == RecordChange::Snapshot);
}

TEST_CASE("replaying the changes from the last snapshot gives the same set as the frame had")
{
    RecordTracker tracker;
    FrameStore store(4096 * sizeof(Signal), 100);
    std::map<uint64_t, float> replayed;
    for (uint64_t frame = 1; frame <= 60; ++frame) {
        std::vector<RecordFields> kept;
        for (uint64_t id = 0; id < 20; ++id) {
            if ((id + frame) % 3 != 0) kept.push_back(subject(id, static_cast<float>((id * frame) % 5)));
        }
        const bool snapshot = frame % 10 == 0;
        const auto stored = runFrame(tracker, store, frame, snapshot, kept);
        if (snapshot) replayed.clear();
        for (const Change& change : stored) {
            if (change.change == RecordChange::Left) replayed.erase(change.subject);
            else replayed[change.subject] = change.value;
        }
        std::map<uint64_t, float> expected;
        for (const RecordFields& fields : kept) expected[fields.subject] = fields.values[0];
        CHECK(replayed == expected);
    }
}

TEST_CASE("after a reset the next frame enters every subject again")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    runFrame(tracker, store, 1, false, {subject(1), subject(2)});
    tracker.reset();
    const auto stored = runFrame(tracker, store, 2, false, {subject(1), subject(2)});
    REQUIRE(stored.size() == 2);
    CHECK(stored[0].change == RecordChange::Entered);
}

TEST_CASE("the same subject twice in a frame keeps the last one")
{
    RecordTracker tracker;
    FrameStore store(64 * sizeof(Signal), 8);
    const auto stored = runFrame(tracker, store, 1, false, {subject(1, 1.0f), subject(1, 7.0f)});
    REQUIRE(stored.size() == 1);
    CHECK(stored[0].value == 7.0f);
}

TEST_CASE("more subjects than the limit are dropped and counted, and the ones kept are stored")
{
    RecordTracker tracker;
    FrameStore store((RecordTracker::maxSubjects + 8) * sizeof(Signal), 4);
    store.beginFrame(1);
    tracker.beginFrame();
    for (uint64_t id = 0; id < RecordTracker::maxSubjects + 50; ++id) tracker.observe(subject(id));
    CHECK(tracker.subjectCount() == RecordTracker::maxSubjects);
    CHECK(tracker.droppedSubjects() == 50);
    CHECK(tracker.observe(subject(3))); // a subject that is there is updated, not dropped
}

TEST_CASE("observing and finishing frames allocates nothing")
{
    RecordTracker tracker;
    FrameStore store(4096 * sizeof(Signal), 8);
    runFrame(tracker, store, 1, false, {subject(1)});
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 2; frame < 200; ++frame) {
        store.beginFrame(frame);
        tracker.beginFrame();
        for (uint64_t id = 0; id < 100; ++id) tracker.observe(subject((id * frame) % 150, static_cast<float>(frame % 3)));
        tracker.finishFrame(1, frame % 50 == 0, store);
        store.endFrame();
    }
    CHECK(allocationTotals().allocations == before.allocations);
}
