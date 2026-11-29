// Tests of TelemetryMeter: the core measuring itself, as metrics: the signals a frame wrote, their bytes, and how much of the ring is full.
#include <doctest/doctest.h>

#include "engine/telemetry/TelemetryMeter.hpp"

using namespace Lens::Internal;

namespace {

    double valueOf(Telemetry& core, const char* name)
    {
        const FrameStore::FrameView view = core.store().frameAt(core.store().frameCount() - 1);
        const uint32_t id = core.topics().find(name)->id();
        for (size_t i = 0; i < view.size(); ++i) {
            if (view[i].topic == id) return view[i].first;
        }
        return -1.0;
    }

} // namespace

TEST_CASE("the three topics are metrics of the owner telemetry, on from the start, with their units")
{
    Telemetry core;
    TelemetryMeter meter(core);
    for (const char* name : {"telemetry.signals", "telemetry.bytes", "telemetry.ringUsed"}) {
        const Topic* topic = core.topics().find(name);
        REQUIRE(topic != nullptr);
        CHECK(topic->kind() == SignalKind::Metric);
        CHECK(topic->owner() == "telemetry");
        CHECK(topic->on());
    }
    CHECK(core.topics().find("telemetry.bytes")->unit() == "B");
    CHECK(core.topics().find("telemetry.ringUsed")->unit() == "%");
    CHECK_THROWS_AS(static_cast<void>(TelemetryMeter{core}), std::invalid_argument); // made twice: refused
}

TEST_CASE("a frame says how many signals it wrote and what they took, not counting the three it adds")
{
    Telemetry core;
    TelemetryMeter meter(core);
    Topic& other = core.topics().add({"x.metric", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});
    core.beginFrame(1);
    for (int i = 0; i < 7; ++i) LENS_METRIC(other, 1.0);
    meter.emit();
    core.endFrame();
    CHECK(valueOf(core, "telemetry.signals") == 7.0);
    CHECK(valueOf(core, "telemetry.bytes") == 7.0 * sizeof(Signal));
    CHECK(core.store().frameAt(0).size() == 10);
}

TEST_CASE("the ring in use grows to a full ring and stays there: a percent from 0 to 100")
{
    Telemetry core(TelemetryLimits{64 * sizeof(Signal), 8, 10});
    TelemetryMeter meter(core);
    Topic& other = core.topics().add({"x.metric", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});
    double previous = 0.0;
    for (uint64_t frame = 1; frame <= 40; ++frame) {
        core.beginFrame(frame);
        for (int i = 0; i < 5; ++i) LENS_METRIC(other, 1.0);
        meter.emit();
        core.endFrame();
        const double used = valueOf(core, "telemetry.ringUsed");
        CHECK(used >= previous);
        CHECK(used <= 100.0);
        previous = used;
    }
    CHECK(previous == doctest::Approx(100.0)); // the ring has wrapped: it is full
}
