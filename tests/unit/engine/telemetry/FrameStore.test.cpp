// Tests of FrameStore: the signals of a frame, the byte cap that is never passed, the oldest frame being the one that goes, and what a span does at the edges of a frame.
#include <doctest/doctest.h>

#include <chrono>
#include <thread>
#include "engine/telemetry/FrameStore.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    constexpr size_t smallRing = 32 * sizeof(Signal);

    void addFrame(FrameStore& store, uint64_t frame, int metrics)
    {
        store.beginFrame(frame);
        for (int i = 0; i < metrics; ++i) store.addMetric(1, static_cast<double>(i));
        store.endFrame();
    }

} // namespace

TEST_CASE("a cap that holds too few signals, or no frames at all, is refused with a reason")
{
    CHECK_THROWS_AS(FrameStore(sizeof(Signal) * (FrameStore::minimumSignals - 1), 4), std::invalid_argument);
    CHECK_THROWS_AS(FrameStore(smallRing, 0), std::invalid_argument);
    CHECK_NOTHROW(FrameStore(sizeof(Signal) * FrameStore::minimumSignals, 1));
}

TEST_CASE("a finished frame returns its signals in the order they were made")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(7);
    store.addMetric(3, 1.5);
    store.addRecord(4, RecordChange::Entered, {42, {1, 2, 3, 4}});
    store.addMetric(3, 2.5);
    store.endFrame();
    REQUIRE(store.frameCount() == 1);
    const FrameStore::FrameView frame = store.frameAt(0);
    CHECK(frame.frame() == 7);
    REQUIRE(frame.size() == 3);
    CHECK(frame[0].kind == SignalKind::Metric);
    CHECK(frame[0].first == 1.5);
    CHECK(frame[1].kind == SignalKind::Record);
    CHECK(frame[1].record.subject == 42);
    CHECK(frame[1].change == RecordChange::Entered);
    CHECK(frame[2].first == 2.5);
}

TEST_CASE("the frame that is running can be read as far as it has got, and is empty when none runs")
{
    FrameStore store(smallRing, 4);
    CHECK(store.currentFrame().size() == 0);
    store.beginFrame(5);
    CHECK(store.currentFrame().size() == 0);
    store.addMetric(1, 1.5);
    store.addMetric(2, 2.5);
    CHECK(store.currentFrame().frame() == 5);
    REQUIRE(store.currentFrame().size() == 2);
    CHECK(store.currentFrame()[1].first == 2.5);
    store.endFrame();
    CHECK(store.currentFrame().size() == 0);
    store.beginFrame(6);
    store.addMetric(3, 9.0);
    REQUIRE(store.currentFrame().size() == 1); // only this frame's
    CHECK(store.currentFrame()[0].topic == 3);
}

TEST_CASE("a running frame that has wrapped the ring is read from its start")
{
    FrameStore store(smallRing, 8);
    for (uint64_t frame = 1; frame <= 5; ++frame) addFrame(store, frame, 10); // the ring has been written over
    store.beginFrame(6);
    for (int i = 0; i < 12; ++i) store.addMetric(1, static_cast<double>(i));
    const FrameStore::FrameView view = store.currentFrame();
    REQUIRE(view.size() == 12);
    for (size_t i = 0; i < view.size(); ++i) CHECK(view[i].first == static_cast<double>(i));
}

TEST_CASE("an empty frame is stored as an empty frame")
{
    FrameStore store(smallRing, 4);
    addFrame(store, 1, 0);
    REQUIRE(store.frameCount() == 1);
    CHECK(store.frameAt(0).size() == 0);
}

TEST_CASE("the table keeps the last frames and drops the oldest when it is full")
{
    FrameStore store(smallRing, 3);
    for (uint64_t frame = 1; frame <= 5; ++frame) addFrame(store, frame, 2);
    REQUIRE(store.frameCount() == 3);
    CHECK(store.frameAt(0).frame() == 3);
    CHECK(store.frameAt(2).frame() == 5);
}

TEST_CASE("when the ring is full the oldest frame is the one overwritten, and no frame has a hole at its start")
{
    FrameStore store(smallRing, 100); // room for 32 signals, frames of 10: three whole frames fit
    for (uint64_t frame = 1; frame <= 10; ++frame) {
        store.beginFrame(frame);
        for (int i = 0; i < 10; ++i) store.addMetric(1, static_cast<double>(frame * 100 + static_cast<uint64_t>(i)));
        store.endFrame();
        for (size_t at = 0; at < store.frameCount(); ++at) {
            const FrameStore::FrameView view = store.frameAt(at);
            REQUIRE(view.size() == 10);
            for (size_t i = 0; i < view.size(); ++i) CHECK(view[i].first == doctest::Approx(static_cast<double>(view.frame() * 100 + i))); // the content is that frame's own
        }
        CHECK(store.frameAt(store.frameCount() - 1).frame() == frame); // the newest is always there
    }
    CHECK(store.frameCount() == 3);
    CHECK(store.frameAt(0).frame() == 8);
}

TEST_CASE("a long run never uses more than the cap: the ring stays the size it was made")
{
    FrameStore store(smallRing, 50);
    const size_t cap = store.byteCapacity();
    CHECK(cap <= smallRing);
    for (uint64_t frame = 1; frame <= 20000; ++frame) {
        addFrame(store, frame, static_cast<int>(frame % 7));
        CHECK(store.byteCapacity() == cap);
        CHECK(store.frameCount() <= 50);
    }
    CHECK(store.frameAt(store.frameCount() - 1).frame() == 20000);
}

TEST_CASE("a frame with more signals than the ring holds keeps the first ones and counts the rest as dropped")
{
    FrameStore store(smallRing, 4);
    addFrame(store, 1, 100);
    REQUIRE(store.frameCount() == 1);
    CHECK(store.frameAt(0).size() == store.signalCapacity());
    CHECK(store.droppedSignals() == 100 - store.signalCapacity());
}

TEST_CASE("a signal outside a frame is dropped and counted")
{
    FrameStore store(smallRing, 4);
    store.addMetric(1, 1.0);
    CHECK(store.droppedSignals() == 1);
    CHECK(store.frameCount() == 0);
    store.beginFrame(1);
    store.endFrame();
    store.addMetric(1, 1.0);
    CHECK(store.droppedSignals() == 2);
}

TEST_CASE("beginning a frame while one is open closes the open one first, whole")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    store.addMetric(1, 1.0);
    store.beginFrame(2);
    store.endFrame();
    REQUIRE(store.frameCount() == 2);
    CHECK(store.frameAt(0).frame() == 1);
    CHECK(store.frameAt(0).size() == 1);
    CHECK(store.frameAt(1).size() == 0);
}

TEST_CASE("spans nest: depth counts the open ones, durations are measured, and a parent comes before its children")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    const auto outer = store.beginSpan(1);
    const auto inner = store.beginSpan(2);
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    store.endSpan(inner);
    store.endSpan(outer);
    const auto after = store.beginSpan(3);
    store.endSpan(after);
    store.endFrame();
    const FrameStore::FrameView frame = store.frameAt(0);
    REQUIRE(frame.size() == 3);
    CHECK(frame[0].topic == 1);
    CHECK(frame[0].depth == 0);
    CHECK(frame[1].topic == 2);
    CHECK(frame[1].depth == 1);
    CHECK(frame[2].depth == 0);
    CHECK(frame[1].second >= 2.0);
    CHECK(frame[0].second >= frame[1].second);
    CHECK(frame[1].first >= frame[0].first);
}

TEST_CASE("a span keeps the detail it was ended with, and none means zero")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    store.endSpan(store.beginSpan(1), 42);
    store.endSpan(store.beginSpan(2));
    store.endFrame();
    CHECK(store.frameAt(0)[0].record.subject == 42);
    CHECK(store.frameAt(0)[1].record.subject == 0);
}

TEST_CASE("a span still open when the frame ends is closed there, and ending it later changes nothing")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    const auto open = store.beginSpan(1);
    store.endFrame();
    REQUIRE(store.frameCount() == 1);
    const double closedAt = store.frameAt(0)[0].second;
    CHECK(closedAt >= 0.0);
    store.beginFrame(2);
    store.endSpan(open); // from the frame before: ignored
    store.addMetric(1, 1.0);
    store.endFrame();
    CHECK(store.frameAt(0)[0].second == closedAt);
    CHECK(store.frameAt(1).size() == 1);
}

TEST_CASE("a span that did not fit has a token that ends nothing and leaves the depth as it was")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    for (size_t i = 0; i < store.signalCapacity(); ++i) store.addMetric(1, 0.0);
    const auto dropped = store.beginSpan(2);
    CHECK(dropped.sequence == FrameStore::noSequence);
    store.endSpan(dropped);
    store.endFrame();
    CHECK(store.frameAt(0).size() == store.signalCapacity());
}

TEST_CASE("writing signals allocates nothing")
{
    FrameStore store(smallRing, 8);
    store.beginFrame(1); // the first frame has run: everything is reserved
    store.endFrame();
    if (!allocationsAreCounted()) return; // only the profile build counts
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 2; frame < 500; ++frame) {
        store.beginFrame(frame);
        const auto span = store.beginSpan(1);
        store.addMetric(2, 1.0);
        store.addRecord(3, RecordChange::Changed, {1, {}});
        store.endSpan(span);
        store.endFrame();
    }
    CHECK(allocationTotals().allocations == before.allocations);
}

TEST_CASE("the work of each topic is counted exactly: the signals written for it, the total, and the frame so far, and dropped ones are not counted")
{
    FrameStore store(smallRing, 4);
    store.beginFrame(1);
    store.addMetric(3, 1.0);
    store.addMetric(3, 2.0);
    store.addRecord(5, RecordChange::Entered, {1, {}});
    store.endSpan(store.beginSpan(7));
    CHECK(store.signalsThisFrame() == 4);
    store.endFrame();
    CHECK(store.signalsThisFrame() == 0);
    CHECK(store.signalsOf(3) == 2);
    CHECK(store.signalsOf(5) == 1);
    CHECK(store.signalsOf(7) == 1);
    CHECK(store.signalsOf(4) == 0);
    CHECK(store.signalsOf(99999) == 0); // not a topic that is counted: nothing, not an error
    CHECK(store.totalSignals() == 4);
    store.addMetric(3, 1.0); // outside a frame: dropped, not counted
    CHECK(store.signalsOf(3) == 2);
    store.beginFrame(2);
    for (size_t i = 0; i < store.signalCapacity() + 10; ++i) store.addMetric(8, 0.0); // more than the ring holds: the extra are dropped
    CHECK(store.signalsOf(8) == store.signalCapacity());
}

TEST_CASE("the share of the ring in use grows from 0 to 1 and stays at 1 when the ring has wrapped")
{
    FrameStore store(smallRing, 100);
    CHECK(store.ringUsed() == 0.0);
    store.beginFrame(1);
    for (int i = 0; i < 8; ++i) store.addMetric(1, 0.0);
    store.endFrame();
    CHECK(store.ringUsed() == doctest::Approx(8.0 / static_cast<double>(store.signalCapacity())));
    for (uint64_t frame = 2; frame < 20; ++frame) addFrame(store, frame, 8);
    CHECK(store.ringUsed() == 1.0);
}

TEST_CASE("counting the work allocates nothing")
{
    FrameStore store(smallRing, 8);
    addFrame(store, 1, 3);
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 2; frame < 300; ++frame) addFrame(store, frame, 5);
    CHECK(allocationTotals().allocations == before.allocations);
}

TEST_CASE("a span timed by someone else is stored finished, at depth 0, with its own start and duration, and counted")
{
    FrameStore store(smallRing, 4);
    store.addFinishedSpan(1, 0.0, 1.0); // outside a frame: dropped
    CHECK(store.droppedSignals() == 1);
    store.beginFrame(1);
    store.addFinishedSpan(4, 0.25, 1.5, 9);
    const auto open = store.beginSpan(5); // a span that is open does not change the depth of the one written finished
    store.addFinishedSpan(6, 0.5, 2.0);
    store.endSpan(open);
    store.endFrame();
    const FrameStore::FrameView frame = store.frameAt(0);
    REQUIRE(frame.size() == 3);
    CHECK(frame[0].kind == SignalKind::Span);
    CHECK(frame[0].first == 0.25);
    CHECK(frame[0].second == 1.5);
    CHECK(frame[0].depth == 0);
    CHECK(frame[0].record.subject == 9);
    CHECK(frame[2].depth == 0);
    CHECK(store.signalsOf(4) == 1);
}
