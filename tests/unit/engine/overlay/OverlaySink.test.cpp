// Tests of OverlaySink: the latest figure of every topic from the frames it is given, for each kind of signal, and that it allocates nothing once the topics are there.
#include <doctest/doctest.h>

#include "engine/overlay/OverlaySink.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    struct Fixture {
        Telemetry core;
        OverlaySink sink{core.topics()};
        Topic& metric = core.topics().add({"a.metric", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, "ms"});
        Topic& span = core.topics().add({"a.span", SignalKind::Span, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, "ms"});
        Topic& record = core.topics().add({"a.record", SignalKind::Record, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});

        Fixture() { core.addSink(sink); }
    };

} // namespace

TEST_CASE("a topic that has not been in a frame is not seen")
{
    Fixture f;
    CHECK_FALSE(f.sink.sampleOf(f.metric.id()).seen);
    CHECK_FALSE(f.sink.sampleOf(9999).seen);
    f.core.beginFrame(1);
    f.core.endFrame();
    CHECK_FALSE(f.sink.sampleOf(f.metric.id()).seen);
    CHECK(f.sink.framesSeen() == 1);
}

TEST_CASE("a metric shows its last value of the frame, a span the time of all its spans, a record how many changes it stored")
{
    Fixture f;
    f.core.beginFrame(1);
    LENS_METRIC(f.metric, 1.0);
    LENS_METRIC(f.metric, 2.5);
    {
        LENS_SPAN(f.span);
    }
    {
        LENS_SPAN(f.span);
    }
    LENS_RECORD(f.record, [] { return RecordFields{1, {}}; });
    LENS_RECORD(f.record, [] { return RecordFields{2, {}}; });
    f.core.endFrame();
    CHECK(f.sink.sampleOf(f.metric.id()).seen);
    CHECK(f.sink.sampleOf(f.metric.id()).value == 2.5);
    CHECK(f.sink.sampleOf(f.metric.id()).signals == 2);
    CHECK(f.sink.sampleOf(f.span.id()).signals == 2);
    CHECK(f.sink.sampleOf(f.span.id()).value >= 0.0);
    CHECK(f.sink.sampleOf(f.record.id()).value == 2.0); // two subjects entered
    CHECK(f.sink.sampleOf(f.record.id()).frame == 1);
}

TEST_CASE("a record that changes nothing stores nothing, so its figure stays at the frame it last changed")
{
    Fixture f;
    for (uint64_t frame = 1; frame <= 3; ++frame) {
        f.core.beginFrame(frame);
        LENS_RECORD(f.record, [] { return RecordFields{1, {}}; });
        f.core.endFrame();
    }
    CHECK(f.sink.sampleOf(f.record.id()).frame == 1);
    CHECK(f.sink.sampleOf(f.record.id()).value == 1.0);
}

TEST_CASE("each frame starts the figures of a topic again, and a topic that is missing from a frame keeps its last one")
{
    Fixture f;
    f.core.beginFrame(1);
    f.core.endFrame();
    f.core.beginFrame(2);
    LENS_METRIC(f.metric, 7.0);
    f.core.endFrame();
    f.core.beginFrame(3);
    LENS_METRIC(f.metric, 8.0);
    LENS_METRIC(f.metric, 9.0);
    f.core.endFrame();
    CHECK(f.sink.sampleOf(f.metric.id()).signals == 2); // not 3: the frame before was not added
    f.core.beginFrame(4);
    f.core.endFrame();
    CHECK(f.sink.sampleOf(f.metric.id()).value == 9.0); // not in frame 4: what it was is kept
    CHECK(f.sink.sampleOf(f.metric.id()).frame == 3);
}

TEST_CASE("a topic made while the sink is there is picked up in the next frame")
{
    Fixture f;
    f.core.beginFrame(1);
    f.core.endFrame();
    Topic& late = f.core.topics().add({"late.topic", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});
    f.core.beginFrame(2);
    LENS_METRIC(late, 4.0);
    f.core.endFrame();
    CHECK(f.sink.sampleOf(late.id()).value == 4.0);
}

TEST_CASE("reading frames allocates nothing once the topics have been seen")
{
    Fixture f;
    const auto frame = [&](uint64_t number) {
        f.core.beginFrame(number);
        LENS_METRIC(f.metric, 1.0);
        {
            LENS_SPAN(f.span);
        }
        LENS_RECORD(f.record, [&] { return RecordFields{number % 4, {}}; });
        f.core.endFrame();
    };
    frame(1);
    frame(2);
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t i = 3; i < 300; ++i) frame(i);
    CHECK(allocationTotals().allocations == before.allocations);
}
