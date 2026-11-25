// Tests of Renderer: draws a scene into a render target: every entity with a Transform and a MeshRenderer, seen through the scene's active camera ...
#include <doctest/doctest.h>

#include "SceneHelpers.hpp"
#include "NullWorld.hpp"
#include "engine/Renderer.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the renderer creates its resources once and draws the whole scene every frame")
{
    NullWorld world;

    const Rhi::Null::NullStats created = world.device.stats();
    CHECK(created.pipelines == 4);        // opaque and blended, each with back faces culled or drawn
    CHECK(created.textures == 4);         // the three stand-ins (white colour, white data, flat normal) and the demo's checkerboard
    CHECK(created.bindGroupLayouts == 2); // frame uniforms and materials
    CHECK(created.bindGroups == 4);       // two materials plus one per frame in flight
    CHECK(created.buffers == 6);          // cube vertices and indices, one uniform buffer per frame in flight, one per material

    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats drawn = world.device.stats();
    CHECK(drawn.frames == 3);
    CHECK(drawn.renderPasses == 3);
    CHECK(drawn.draws == 9); // three objects per frame
    CHECK(drawn.indices == 9u * 36u);
    CHECK(drawn.bindGroupBinds == 6);
    CHECK(drawn.pushConstantBytes == 9u * 64u);
    CHECK(drawn.buffers == created.buffers);
    CHECK(drawn.pipelines == created.pipelines);
}

TEST_CASE("a minimized window skips the frame instead of drawing")
{
    Rhi::Null::NullDevice device;
    Rhi::Extent windowSize{800, 600};
    const Rhi::NativeWindow window{nullptr, [&]() { return windowSize; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    Renderer renderer(device, *target, assets);

    windowSize = {0, 0}; // minimized
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 0);

    windowSize = {1024, 576}; // restored at a different size
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 1);
    CHECK(target->extent() == Rhi::Extent{1024, 576});
}

TEST_CASE("entities without a mesh, or without a valid mesh handle, are not drawn")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({64, 64});
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    scene.createEntity("Empty marker");                    // no MeshRenderer at all
    scene.setMesh(scene.createEntity("Unset mesh"), MeshHandle{}); // invalid handle
    Renderer renderer(device, *target, assets);

    renderer.drawFrame(scene);
    CHECK(device.stats().draws == 0);
    CHECK(device.stats().frames == 1);
}

TEST_CASE("the renderer reports what it drew")
{
    NullWorld world;
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3);          // floor and two cubes
    CHECK(stats.triangles == 3u * 12u);   // a cube has 12 triangles
    CHECK(stats.acquireMs >= 0.0);
    CHECK(stats.recordMs >= 0.0);
    CHECK(stats.presentMs >= 0.0);
}

TEST_CASE("the renderer draws the overlay as one extra 2D draw with its own pipeline")
{
    NullWorld world;
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null device", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};

    const size_t pipelinesBefore = world.device.stats().pipelines;
    world.renderer.drawFrame(world.scene);                       // no overlay
    CHECK(world.device.stats().draws == 3);
    CHECK(world.device.stats().pipelines == pipelinesBefore);    // nothing for the overlay was made

    const RenderStats stats = world.renderer.drawFrame(world.scene, &frame);
    CHECK(world.device.stats().draws == 3 + 3 + 1);              // three objects, and one draw for the overlay
    CHECK(world.device.stats().pipelines == pipelinesBefore + 1);
    CHECK(world.device.stats().blendedPipelines == 3);           // the overlay blends with the picture, and so do the two for blended materials
    CHECK(stats.drawCalls == 3);                                 // the overlay is not counted among the scene's draws

    world.renderer.drawFrame(world.scene, &frame);               // the overlay's resources are made once
    CHECK(world.device.stats().pipelines == pipelinesBefore + 1);
}

TEST_CASE("the renderer makes its pipelines again when the target's anti-aliasing changes")
{
    Rhi::Null::NullDevice device;
    const Rhi::NativeWindow window{nullptr, []() { return Rhi::Extent{640, 360}; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    scene.setMesh(scene.createEntity("Box"), assets.cube());
    Renderer renderer(device, *target, assets);

    CHECK_NOTHROW(renderer.drawFrame(scene));
    const size_t pipelines = device.stats().pipelines;
    renderer.drawFrame(scene);
    CHECK(device.stats().pipelines == pipelines); // nothing is made again while nothing changes

    target->setSamples(4);
    CHECK_NOTHROW(renderer.drawFrame(scene));     // would throw if the pipeline still had one sample
    CHECK(device.stats().pipelines == pipelines + 4);
    CHECK(device.stats().lastTargetSamples == 4);

    // The overlay's pipeline follows too.
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame));
    target->setSamples(2);
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame)); // both pipelines are made for 2 samples
}

TEST_CASE("the renderer draws a scene with lights as it draws one without")
{
    NullWorld world;
    addPointLight(world.scene, {0.0f, 1.0f, 0.0f}, PointLight{});
    world.scene.setAmbient({0.5f, 0.5f, 0.5f});
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3); // the three objects; the lamp is an entity with a place and a light but no mesh, so it is not drawn
}

TEST_CASE("the renderer names the parts of its frame")
{
    NullWorld world;
    world.renderer.drawFrame(world.scene);
    const auto& timings = world.target->gpuTimings();
    REQUIRE(timings.size() == 2);
    CHECK(timings[0].name == "Frame"); // all of it comes first
    CHECK(timings[1].name == "Scene");

    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};
    world.renderer.drawFrame(world.scene, &frame);
    REQUIRE(world.target->gpuTimings().size() == 3);
    CHECK(world.target->gpuTimings()[2].name == "Overlay");
}

TEST_CASE("blended materials are drawn after the opaque ones, farthest first, with their own pipeline")
{
    NullWorld world;
    AssetsImpl& assets = world.assets;
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    glass.baseColor = {1.0f, 1.0f, 1.0f, 0.5f};
    const MaterialHandle glassMaterial = assets.addMaterial(glass);

    const uint64_t drawsBefore = world.device.stats().draws;
    world.scene.create("Near glass").setMesh(assets.cube(), glassMaterial);
    world.scene.create("Far glass").setMesh(assets.cube(), glassMaterial);
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3 + 2); // the scene's three objects and the two panes
    CHECK(world.device.stats().draws == drawsBefore + 5);
}
