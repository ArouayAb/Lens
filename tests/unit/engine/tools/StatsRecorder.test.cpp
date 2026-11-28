// Tests of StatsRecorder: what is recorded at the end of a frame, and what is not when collecting is off.
#include <doctest/doctest.h>

#include <memory>
#include <string>
#include "backends/DeviceFactory.hpp"
#include "engine/tools/StatsRecorder.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    FrameFigures someFigures()
    {
        FrameFigures figures;
        figures.drawn.drawCalls = 7;
        figures.drawn.triangles = 1234;
        figures.drawn.acquireMs = 1.0;
        figures.drawn.recordMs = 2.0;
        figures.drawn.presentMs = 3.0;
        figures.entities = 5;
        figures.meshes = 4;
        figures.materials = 3;
        figures.meshBytes = 1000;
        figures.textureBytes = 2000;
        return figures;
    }

} // namespace

TEST_CASE("frames are counted even when nothing is collected, and then nothing else is recorded")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.frameFinished(false, someFigures());
    CHECK(recorder.stats().frame == 1);
    CHECK(recorder.stats().drawCalls == 0);
    CHECK(recorder.stats().entities == 0);
    CHECK(recorder.stats().memory.meshBytes == 0);
}

TEST_CASE("a collected frame records what was drawn, the counts, the stage times and the asset memory")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.setEventsTime(0.25);
    recorder.setEntitiesTime(0.5);
    recorder.frameFinished(true, someFigures());

    const EngineStats& stats = recorder.stats();
    CHECK(stats.frame == 1);
    CHECK(stats.drawCalls == 7);
    CHECK(stats.triangles == 1234);
    CHECK(stats.entities == 5);
    CHECK(stats.meshes == 4);
    CHECK(stats.materials == 3);
    CHECK(stats.stages.events == 0.25);
    CHECK(stats.stages.entities == 0.5);
    CHECK(stats.stages.acquire == 1.0);
    CHECK(stats.stages.record == 2.0);
    CHECK(stats.stages.present == 3.0);
    CHECK(stats.memory.meshBytes == 1000);
    CHECK(stats.memory.textureBytes == 2000);
}

TEST_CASE("what each pass drew is recorded with the frame, with the names cut to fit")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    FrameFigures figures = someFigures();
    figures.drawn.passes[0] = {"Shadows", {5, 500, 7, 5}};
    figures.drawn.passes[1] = {"A pass with a name that is much too long to fit", {1, 2, 3, 4}};
    figures.drawn.passCount = 2;
    recorder.frameFinished(true, figures);

    const EngineStats& stats = recorder.stats();
    REQUIRE(stats.passCount == 2);
    CHECK(std::string(stats.passes[0].name) == "Shadows");
    CHECK(stats.passes[0].drawCalls == 5);
    CHECK(stats.passes[0].triangles == 500);
    CHECK(stats.passes[0].entitiesSeen == 7);
    CHECK(stats.passes[0].entitiesDrawn == 5);
    CHECK(std::string(stats.passes[1].name) == "A pass with a name that"); // 23 letters and the end
    CHECK(stats.passes[1].entitiesDrawn == 4);
}

TEST_CASE("what the frame allocated is recorded with it, and not when nothing is collected")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    AllocationStats allocations;
    allocations.counted = true;
    allocations.allocations = 33;
    allocations.bytes = 999;

    StatsRecorder off(*device);
    off.setAllocations(allocations);
    off.frameFinished(false, someFigures());
    CHECK_FALSE(off.stats().allocations.counted);

    StatsRecorder on(*device);
    on.setAllocations(allocations);
    on.frameFinished(true, someFigures());
    CHECK(on.stats().allocations.counted);
    CHECK(on.stats().allocations.allocations == 33);
    CHECK(on.stats().allocations.bytes == 999);
}

TEST_CASE("the physics numbers of the frame are recorded with it, and not when nothing is collected")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    PhysicsStats physics;
    physics.bodies = 40;
    physics.awakeBodies = 12;
    physics.steps = 2;
    physics.stepMs = 1.5;

    StatsRecorder off(*device);
    off.setPhysics(physics);
    off.frameFinished(false, someFigures());
    CHECK(off.stats().physics.bodies == 0);

    StatsRecorder on(*device);
    on.setPhysics(physics);
    on.frameFinished(true, someFigures());
    CHECK(on.stats().physics.bodies == 40);
    CHECK(on.stats().physics.awakeBodies == 12);
    CHECK(on.stats().physics.steps == 2);
    CHECK(on.stats().physics.stepMs == 1.5);
}

TEST_CASE("the frame times go to the collector's history")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.addFrameTime(16.0);
    recorder.addFrameTime(20.0);
    CHECK(recorder.collector().historyCount() == 2);
    CHECK(recorder.stats().frameTime.latest == 20.0);
}

TEST_CASE("the slow figures (memory, CPU load) are sampled on the first collected frame and are sane")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.frameFinished(true, someFigures());
    CHECK(recorder.stats().cpuLoad == 0.0); // the first sample has nothing to compare with
    recorder.frameFinished(true, someFigures()); // within the second: no new sample, nothing breaks
    CHECK(recorder.stats().cpuLoad >= 0.0);
    CHECK(recorder.stats().frame == 2);
}

// --- On the telemetry core ---

TEST_CASE("in the engine the metrics join the frame that is running, next to what others wrote, and the struct is the same")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    Telemetry core;
    StatsRecorder recorder(*device, core);
    Topic& span = core.topics().add({"other.span", SignalKind::Span, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});
    core.beginFrame(0);
    {
        LENS_SPAN(span);
    }
    recorder.setEventsTime(0.25);
    recorder.frameFinished(true, someFigures());
    core.endFrame();

    CHECK(recorder.stats().drawCalls == 7);
    CHECK(recorder.stats().stages.events == 0.25);
    const FrameStore::FrameView frame = core.store().frameAt(core.store().frameCount() - 1);
    size_t spans = 0;
    double drawCalls = -1.0;
    for (size_t i = 0; i < frame.size(); ++i) {
        spans += frame[i].kind == SignalKind::Span ? 1 : 0;
        if (frame[i].kind == SignalKind::Metric && core.topics().at(frame[i].topic).name() == "draw.calls") drawCalls = frame[i].first;
    }
    CHECK(spans == 1);
    CHECK(drawCalls == 7.0); // the number is in the one stream anything can read
}

TEST_CASE("with collecting off nothing is emitted at all, only the frame counter moves")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    Telemetry core;
    StatsRecorder recorder(*device, core);
    core.beginFrame(0);
    recorder.setEventsTime(1.0);
    recorder.frameFinished(false, someFigures());
    CHECK(core.store().currentFrame().size() == 0);
    core.endFrame();
    CHECK(recorder.stats().frame == 1);
}

TEST_CASE("a frame time is in the statistics at once, as it was before the metrics")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.addFrameTime(16.0);
    recorder.addFrameTime(20.0);
    CHECK(recorder.stats().frameTime.latest == 20.0);
    CHECK(recorder.stats().frameTime.average == 18.0);
    CHECK(recorder.collector().historyCount() == 2);
}

TEST_CASE("the figures of the slow samples stay until they are sampled again")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    StatsRecorder recorder(*device);
    recorder.frameFinished(true, someFigures());
    const uint64_t process = recorder.stats().memory.process;
    CHECK(process > 0); // the first frame samples at once
    recorder.frameFinished(true, someFigures());
    CHECK(recorder.stats().memory.process == process); // not sampled again within the second: what it was is kept
    CHECK(recorder.stats().frame == 2);
}
