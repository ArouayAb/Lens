// Tests of DebugRenderer: draws the debug lines of a frame with a pipeline of its own: lines, depth tested but not depth written, seen through ...
#include <doctest/doctest.h>

#include "NullWorld.hpp"
#include "engine/DebugRenderer.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the renderer draws debug lines as one extra draw of lines, in their own region, and not among the scene's draws")
{
    NullWorld world;
    DebugDrawImpl debug;
    debug.setEnabled(true);
    debug.sphere({0, 0, 0}, 1.0f);
    debug.axes(Transform{});

    const RenderStats none = world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().unindexedDraws == 0);
    CHECK(none.drawCalls == 3);

    const size_t pipelines = world.device.stats().pipelines;
    const RenderStats stats = world.renderer.drawFrame(world.scene, nullptr, &debug.vertices());
    CHECK(stats.drawCalls == 3);                                          // the scene's own draws are unchanged
    CHECK(world.device.stats().unindexedDraws == 1);
    CHECK(world.device.stats().vertices == debug.vertices().size());
    CHECK(world.device.stats().pipelines == pipelines + 1);               // the debug pipeline
    const auto& timings = world.target->gpuTimings();
    REQUIRE(timings.size() == 3);
    CHECK(timings[2].name == "Debug lines");

    world.renderer.drawFrame(world.scene, nullptr, &debug.vertices());    // made once
    CHECK(world.device.stats().pipelines == pipelines + 1);

    std::vector<DebugVertex> nothing;
    world.renderer.drawFrame(world.scene, nullptr, &nothing);              // an empty list draws nothing
    CHECK(world.device.stats().unindexedDraws == 2);                      // (the two before)
}
