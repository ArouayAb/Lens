// Tests of Topic and the three macros: what a topic that is Off costs (nothing is worked out), and what one that is on stores.
#include <doctest/doctest.h>

#include "engine/telemetry/TopicRegistry.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    struct Fixture {
        FrameStore store{64 * sizeof(Signal), 8};
        TopicRegistry registry{store};

        Topic& add(const char* name, SignalKind kind)
        {
            return registry.add({name, kind, "test", TelemetryMode::Armed, false});
        }
        // Topics start Off: this is the engine's mode reaching them at a frame boundary.
        void turnOn() { registry.applyModes(TelemetryMode::Deep, false); }
    };

    int evaluations = 0;
    double expensiveValue()
    {
        ++evaluations;
        return 2.5;
    }

} // namespace

TEST_CASE("a new topic is Off and says what it is")
{
    Fixture f;
    Topic& topic = f.registry.add({"lights.kept", SignalKind::Record, "lighting", TelemetryMode::Deep, true});
    CHECK_FALSE(topic.on());
    CHECK(topic.mode() == TelemetryMode::Off);
    CHECK(topic.name() == "lights.kept");
    CHECK(topic.owner() == "lighting");
    CHECK(topic.kind() == SignalKind::Record);
    CHECK(topic.level() == TelemetryMode::Deep);
    CHECK(topic.escalates());
}

TEST_CASE("a metric on a topic that is Off does not work out its value and stores nothing")
{
    Fixture f;
    Topic& topic = f.add("frame.cost", SignalKind::Metric);
    evaluations = 0;
    f.store.beginFrame(1);
    for (int i = 0; i < 1000; ++i) LENS_METRIC(topic, expensiveValue());
    f.store.endFrame();
    CHECK(evaluations == 0);
    CHECK(f.store.frameAt(0).size() == 0);
}

TEST_CASE("the lambda of a record is not called for a topic that is Off")
{
    Fixture f;
    Topic& topic = f.add("lights.kept", SignalKind::Record);
    int calls = 0;
    f.registry.beginRecords();
    for (int i = 0; i < 1000; ++i) {
        LENS_RECORD(topic, [&] {
            ++calls;
            return RecordFields{1, {}};
        });
    }
    f.registry.finishRecords(false);
    CHECK(calls == 0);
}

TEST_CASE("a span on a topic that is Off records nothing")
{
    Fixture f;
    Topic& topic = f.add("physics.step", SignalKind::Span);
    f.store.beginFrame(1);
    {
        LENS_SPAN(topic);
    }
    f.store.endFrame();
    CHECK(f.store.frameAt(0).size() == 0);
}

TEST_CASE("a metric on a topic that is on is stored with the value and the topic")
{
    Fixture f;
    Topic& topic = f.add("frame.cost", SignalKind::Metric);
    f.turnOn();
    evaluations = 0;
    f.store.beginFrame(1);
    LENS_METRIC(topic, expensiveValue());
    f.store.endFrame();
    CHECK(evaluations == 1);
    REQUIRE(f.store.frameAt(0).size() == 1);
    CHECK(f.store.frameAt(0)[0].first == 2.5);
    CHECK(f.store.frameAt(0)[0].topic == topic.id());
}

TEST_CASE("a span on a topic that is on is stored with its duration, and spans nest")
{
    Fixture f;
    Topic& outer = f.add("frame.update", SignalKind::Span);
    Topic& inner = f.add("frame.physics", SignalKind::Span);
    f.turnOn();
    f.store.beginFrame(1);
    {
        LENS_SPAN(outer);
        {
            LENS_SPAN(inner);
        }
    }
    f.store.endFrame();
    const FrameStore::FrameView frame = f.store.frameAt(0);
    REQUIRE(frame.size() == 2);
    CHECK(frame[0].topic == outer.id());
    CHECK(frame[1].topic == inner.id());
    CHECK(frame[1].depth == 1);
    CHECK(frame[0].second >= frame[1].second);
}

TEST_CASE("a record on a topic that is on is kept for the frame and stored as entered")
{
    Fixture f;
    Topic& topic = f.add("lights.kept", SignalKind::Record);
    f.turnOn();
    f.store.beginFrame(1);
    f.registry.beginRecords();
    LENS_RECORD(topic, [] { return RecordFields{11, {0.5f, 0, 0, 0}}; });
    f.registry.finishRecords(false);
    f.store.endFrame();
    REQUIRE(f.store.frameAt(0).size() == 1);
    CHECK(f.store.frameAt(0)[0].change == RecordChange::Entered);
    CHECK(f.store.frameAt(0)[0].record.subject == 11);
}

TEST_CASE("emitting from a topic that is on or Off allocates nothing")
{
    Fixture f;
    Topic& metric = f.add("frame.cost", SignalKind::Metric);
    Topic& span = f.add("frame.update", SignalKind::Span);
    Topic& record = f.add("lights.kept", SignalKind::Record);
    f.turnOn();
    f.store.beginFrame(1);
    f.registry.beginRecords();
    f.registry.finishRecords(false);
    f.store.endFrame(); // the first frame has run
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 2; frame < 300; ++frame) {
        f.store.beginFrame(frame);
        f.registry.beginRecords();
        LENS_METRIC(metric, 1.0);
        {
            LENS_SPAN(span);
        }
        LENS_RECORD(record, [&] { return RecordFields{frame % 5, {}}; });
        f.registry.finishRecords(false);
        f.store.endFrame();
        if (frame == 150) f.registry.applyModes(TelemetryMode::Off, false); // and Off
    }
    CHECK(allocationTotals().allocations == before.allocations);
}
