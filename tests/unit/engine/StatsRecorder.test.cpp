// Tests of StatsRecorder: what is recorded at the end of a frame, and what is not when collecting is off.
#include <doctest/doctest.h>

#include <memory>
#include "backends/DeviceFactory.hpp"
#include "engine/StatsRecorder.hpp"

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
