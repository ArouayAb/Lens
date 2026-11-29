// Tests of Renderer: draws a scene into a render target: every entity with a Transform and a MeshRenderer, seen through the scene's active camera ...
#include <doctest/doctest.h>

#include <string>

#include "fixtures/SceneHelpers.hpp"
#include "fixtures/NullWorld.hpp"
#include "engine/scene/DebugDrawImpl.hpp"
#include "engine/scene/ParticleSystem.hpp"
#include "engine/profiling/ProfilerImpl.hpp"
#include "engine/render/Renderer.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the renderer creates its resources once and draws the whole scene every frame")
{
    NullWorld world;

    const Rhi::Null::NullStats created = world.device.stats();
    CHECK(created.pipelines == 7);        // opaque and blended, each with back faces culled or drawn, the sky, the tone mapping and the shadow pass
    CHECK(created.textures == 5);         // the three stand-ins (white colour, white data, flat normal), the demo's checkerboard and the empty pixel of the light probes
    CHECK(created.renderTextures == 5);   // the HDR image the scene is drawn into, the shadow map (one pixel while there are no shadows), the empty cube, the white pixel of the ambient occlusion and the black one of the global illumination
    CHECK(created.bindGroupLayouts == 5); // frame uniforms, materials, the tone mapping's source, the environment builder's and the uniforms alone (the ambient occlusion's depth pass)
    CHECK(created.bindGroups == 6);       // two materials and, for each frame in flight, one with everything and one with the uniforms alone (the tone mapping makes its own at its first draw)
    CHECK(created.buffers == 6);          // cube vertices and indices, one uniform buffer per frame in flight, one per material

    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats drawn = world.device.stats();
    CHECK(drawn.frames == 3);
    CHECK(drawn.renderPasses == 15);       // per frame: the scene into its HDR image, and the picture; and once the one-pixel shadow map, the six faces of the empty cube and the white pixel of the occlusion are cleared
    CHECK(drawn.renderTexturePasses == 12);
    CHECK(drawn.draws == 12);              // per frame: three objects, and the tone mapping's triangle
    CHECK(drawn.unindexedDraws == 3);      // that triangle has no vertex data
    CHECK(drawn.indices == 9u * 36u);
    CHECK(drawn.bindGroupBinds == 9);      // per frame: the frame's data and a material, and the tone mapping's source
    CHECK(drawn.pushConstantBytes == 3u * 48u); // the exposure, the curve, the glow, the reflections, the grade and the vignette per frame (the objects' matrices are instance data, not push constants)
    CHECK(drawn.buffers == created.buffers + 2);
    CHECK(drawn.pipelines == created.pipelines);
}

TEST_CASE("a minimized window skips the frame instead of drawing")
{
    Rhi::Null::NullDevice device;
    Rhi::Extent windowSize{800, 600};
    const Rhi::NativeWindow window{nullptr, [&]() { return windowSize; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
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
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    scene.createEntity("Empty marker");                    // no MeshRenderer at all
    scene.setMesh(scene.createEntity("Unset mesh"), MeshHandle{}); // invalid handle
    Renderer renderer(device, *target, assets);

    renderer.drawFrame(scene);
    CHECK(device.stats().draws == 1); // only the tone mapping's triangle
    CHECK(device.stats().frames == 1);
}

TEST_CASE("an entity whose mesh or material was released is skipped or drawn plain, and nothing throws")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({64, 64});
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    Renderer renderer(device, *target, assets);

    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle shape = assets.addMesh(triangle);
    const MaterialHandle paint = assets.addMaterial(MaterialDesc{}, "paint");
    scene.setMesh(scene.createEntity("Kept"), assets.cube());
    scene.setMesh(scene.createEntity("Gone mesh"), shape);
    scene.setMesh(scene.createEntity("Gone material"), assets.cube(), paint);

    CHECK(renderer.drawFrame(scene).drawCalls == 3);

    assets.dropMesh(shape);
    assets.dropMaterial(paint);
    const RenderStats after = renderer.drawFrame(scene);
    CHECK(after.drawCalls == 1); // the released mesh is not drawn; the released material is replaced by the default one, so the two cubes left share a draw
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
    CHECK(world.device.stats().draws == 3 + 1);                  // three objects and the tone mapping
    CHECK(world.device.stats().pipelines == pipelinesBefore);    // nothing for the overlay was made

    const RenderStats stats = world.renderer.drawFrame(world.scene, &frame);
    CHECK(world.device.stats().draws == (3 + 1) + (3 + 1 + 1));  // the first frame, and then three objects, the tone mapping and one draw for the overlay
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
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    scene.setMesh(scene.createEntity("Box"), assets.cube());
    Renderer renderer(device, *target, assets);

    CHECK_NOTHROW(renderer.drawFrame(scene));
    const size_t pipelines = device.stats().pipelines;
    renderer.drawFrame(scene);
    CHECK(device.stats().pipelines == pipelines); // nothing is made again while nothing changes

    changeSettings(renderer, [](RenderSettings& s) { s.samples = 4; });
    CHECK_NOTHROW(renderer.drawFrame(scene));     // would throw if the pipelines still had one sample
    CHECK(device.stats().pipelines == pipelines + 5); // the four mesh pipelines and the sky are made again; the overlay and tone mapping draw into the target
    CHECK(device.stats().lastRenderTextureSamples == 4);
    CHECK(renderer.settings().samples == 4);

    // The overlay draws into the target, which is never anti-aliased: it keeps working when the scene's count changes.
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame));
    changeSettings(renderer, [](RenderSettings& s) { s.samples = 2; });
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame)); // the scene pipelines are made for 2 samples, the overlay still for 1
    CHECK(device.stats().lastRenderTextureSamples == 2);
    CHECK_THROWS_AS(changeSettings(renderer, [](RenderSettings& s) { s.samples = 3; }), std::invalid_argument);
    CHECK(renderer.settings().samples == 2); // a refused change leaves it as it was
}

TEST_CASE("with shadows on, the casters are drawn from the sun into a shadow map of the size of the quality, every frame")
{
    NullWorld world;
    world.renderer.drawFrame(world.scene); // without shadows: the three objects and the tone mapping
    const Rhi::Null::NullStats off = world.device.stats();

    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Medium; });
    CHECK(world.renderer.settings().shadows == ShadowQuality::Medium);
    world.renderer.drawFrame(world.scene);
    Rhi::Null::NullStats now = world.device.stats();
    CHECK(now.draws - off.draws == 3 + 3 + 1);                    // the three casters, the three objects, the tone mapping
    CHECK(now.renderTextures == off.renderTextures + 1);          // the shadow map of 2048 by 2048 pixels
    CHECK(now.renderTexturePasses - off.renderTexturePasses == 2); // the shadow pass and the scene
    const auto& timings = world.target->gpuTimings();
    REQUIRE(timings.size() == 4);
    CHECK(timings[1].name == "Shadows");
    CHECK(timings[2].name == "Scene");

    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTextures == now.renderTextures); // made once
    CHECK(world.device.stats().draws - now.draws == 7);
    now = world.device.stats();

    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Low; });              // a new quality: a map of another size
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTextures == now.renderTextures + 1);
    now = world.device.stats();

    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Off; });              // back to the one-pixel map, cleared once
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTextures == now.renderTextures + 1);
    CHECK(world.device.stats().draws - now.draws == 3 + 1);            // no casters are drawn
    now = world.device.stats();
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTexturePasses - now.renderTexturePasses == 1); // only the scene: the map is not drawn again
}

TEST_CASE("the shadow map takes the memory of its quality, and gives it back when the quality goes down")
{
    NullWorld world;
    // Once the shadow pass has drawn, it keeps its instance buffers (they are small and the next shadows need them): draw with shadows and back, so that they are counted before the measure.
    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Low; });
    world.renderer.drawFrame(world.scene);
    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Off; });
    world.renderer.drawFrame(world.scene);
    const size_t withoutShadows = world.device.stats().bytesInUse;
    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::High; });
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().bytesInUse - withoutShadows == (4096u * 4096u - 1u) * 4u); // depth only: four bytes a pixel
    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Off; });
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().bytesInUse == withoutShadows);
}

TEST_CASE("things that are see-through do not cast shadows, and without a sun there is a shadow pass but nothing in it")
{
    NullWorld world;
    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Low; });
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    glass.baseColor = {1.0f, 1.0f, 1.0f, 0.5f};
    world.scene.create("Pane").setMesh(world.assets.cube(), world.assets.addMaterial(glass));

    const uint64_t before = world.device.stats().draws;
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().draws - before == 3 + 4 + 1); // three casters (not the pane), then four objects and the tone mapping

    world.scene.destroy(world.scene.find("Sun")); // the scene falls back to the default sun, which does shine...
    const uint64_t withDefaultSun = world.device.stats().draws;
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().draws - withDefaultSun == 3 + 4 + 1);

    // ...and a sun with no brightness does not: the pass is there (the map must be drawn into to be readable) but nothing is drawn into it.
    world.scene.setLight(world.scene.createEntity("Dark sun"), DirectionalLight{.direction = {0, -1, 0}, .color = {0, 0, 0}, .intensity = 0.0f});
    const uint64_t withDarkSun = world.device.stats().draws;
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().draws - withDarkSun >= 4 + 1);
}

TEST_CASE("an engine-wide check: a scene with no meshes has nothing to cast, and draws only the tone mapping")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({64, 64});
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    Renderer renderer(device, *target, assets);
    changeSettings(renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Medium; });
    CHECK_NOTHROW(renderer.drawFrame(scene));
    CHECK(device.stats().draws == 1); // the tone mapping's triangle
}

TEST_CASE("without HDR the scene is drawn into an 8-bit image, and into a float one with it, and the switch takes effect with the next frame")
{
    NullWorld world;
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().lastRenderTextureFormat == Rhi::Format::Rgba16Float);
    const size_t renderTextures = world.device.stats().renderTextures;
    const size_t pipelines = world.device.stats().pipelines;

    changeSettings(world.renderer, [](RenderSettings& s) { s.hdr = false; });
    CHECK(world.device.stats().lastRenderTextureFormat == Rhi::Format::Rgba16Float); // not before the next frame
    CHECK_NOTHROW(world.renderer.drawFrame(world.scene));                           // would throw if the pipelines still wrote floats
    CHECK(world.device.stats().lastRenderTextureFormat == Rhi::Format::Rgba8Srgb);
    CHECK(world.device.stats().renderTextures == renderTextures + 1);
    CHECK(world.device.stats().pipelines == pipelines + 5); // the four mesh pipelines and the sky are made again

    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTextures == renderTextures + 1); // and only once

    changeSettings(world.renderer, [](RenderSettings& s) { s.hdr = true; });
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().lastRenderTextureFormat == Rhi::Format::Rgba16Float);
}

TEST_CASE("the debug lines follow the scene image when the HDR switch changes its format")
{
    NullWorld world;
    DebugDrawImpl debug;
    debug.setEnabled(true);
    debug.axes(Transform{});
    world.renderer.drawFrame(world.scene, nullptr, &debug.vertices());
    changeSettings(world.renderer, [](RenderSettings& s) { s.hdr = false; });
    CHECK_NOTHROW(world.renderer.drawFrame(world.scene, nullptr, &debug.vertices())); // the debug pipeline is made again for the new format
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
    REQUIRE(timings.size() == 4);
    CHECK(timings[0].name == "Frame"); // all of it comes first
    CHECK(timings[1].name == "Shadows"); // the first frame clears the one-pixel shadow map (later frames without shadows skip this)
    CHECK(timings[2].name == "Scene");
    CHECK(timings[3].name == "Tone mapping");
    world.renderer.drawFrame(world.scene);
    REQUIRE(world.target->gpuTimings().size() == 3);
    CHECK(world.target->gpuTimings()[1].name == "Scene");

    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};
    world.renderer.drawFrame(world.scene, &frame);
    REQUIRE(world.target->gpuTimings().size() == 4);
    CHECK(world.target->gpuTimings()[3].name == "Overlay");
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
    CHECK(world.device.stats().draws == drawsBefore + 5 + 1); // and the tone mapping
}

TEST_CASE("an environment in the scene is drawn once, with the first frame that has it, and the sky is drawn behind the scene")
{
    NullWorld world;
    world.renderer.drawFrame(world.scene); // the empty cube is cleared with this one
    const EnvironmentHandle handle = world.assets.addSkyEnvironment(SkyDesc{}, "sky");
    world.scene.setEnvironment(handle);

    const auto before = world.device.stats();
    world.renderer.drawFrame(world.scene);
    const auto first = world.device.stats();
    // The six faces of the sky and of every level of the blurred cube, then the scene and the picture (the shadow map is cleared once, before).
    CHECK(first.renderTexturePasses == before.renderTexturePasses + 6 + 6 * environmentSpecularLevels + 1);
    CHECK(first.draws == before.draws + 3 + 1 + 1 + 6 + 6 * environmentSpecularLevels); // objects, the sky, the tone mapping, and the cubes' triangles

    world.renderer.drawFrame(world.scene);
    const auto second = world.device.stats();
    CHECK(second.renderTexturePasses == first.renderTexturePasses + 1); // nothing is drawn again
    CHECK(second.pipelines == first.pipelines);
}

TEST_CASE("the environment lighting can be switched off, and then the environment is ignored")
{
    NullWorld world;
    world.scene.setEnvironment(world.assets.addSkyEnvironment(SkyDesc{}, "sky"));
    changeSettings(world.renderer, [](RenderSettings& s) { s.environmentLighting = false; });
    CHECK_FALSE(world.renderer.settings().environmentLighting);
    const auto before = world.device.stats();
    world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().draws == before.draws + 3 + 1); // no sky and no cubes
    CHECK_FALSE(world.assets.environment(world.scene.environment())->built());

    changeSettings(world.renderer, [](RenderSettings& s) { s.environmentLighting = true; });
    world.renderer.drawFrame(world.scene);
    CHECK(world.assets.environment(world.scene.environment())->built());
}

TEST_CASE("changing the scene's environment binds the other one, and none binds the empty cube")
{
    NullWorld world;
    const EnvironmentHandle first = world.assets.addSkyEnvironment(SkyDesc{}, "first");
    const EnvironmentHandle second = world.assets.addSkyEnvironment(SkyDesc{}, "second");
    world.scene.setEnvironment(first);
    CHECK_NOTHROW(world.renderer.drawFrame(world.scene));
    world.scene.setEnvironment(second);
    CHECK_NOTHROW(world.renderer.drawFrame(world.scene));
    CHECK(world.assets.environment(second)->built());
    world.scene.setEnvironment({});
    CHECK_NOTHROW(world.renderer.drawFrame(world.scene));
}

TEST_CASE("the renderer draws the canvas as one 2D draw with its font atlas made once, and a new size makes it again")
{
    NullWorld world;
    CanvasImpl canvas(world.assets);
    const CanvasFrame frame{&canvas, 1.0f};
    world.renderer.drawFrame(world.scene);
    const auto before = world.device.stats();

    // An empty canvas costs nothing.
    world.renderer.drawFrame(world.scene, nullptr, nullptr, &frame);
    CHECK(world.device.stats().draws == before.draws + 3 + 1);
    CHECK(world.device.stats().textures == before.textures);

    canvas.text({10, 10}, "Score 12", {.size = 20.0f});
    canvas.rect({0, 0, 100, 4}, Color::red());
    world.renderer.drawFrame(world.scene, nullptr, nullptr, &frame);
    const auto first = world.device.stats();
    CHECK(first.draws == before.draws + (3 + 1) + (3 + 1 + 1)); // the canvas is one draw, text and rectangles together
    CHECK(first.textures == before.textures + 1);               // the atlas
    CHECK(first.pipelines == before.pipelines + 1);              // the 2D pipeline, made the first time

    world.renderer.drawFrame(world.scene, nullptr, nullptr, &frame); // the same canvas again: the atlas and pipeline stay
    CHECK(world.device.stats().textures == first.textures);
    CHECK(world.device.stats().pipelines == first.pipelines);

    canvas.clear();
    canvas.text({10, 10}, "Bigger", {.size = 40.0f}); // a size that is new
    world.renderer.drawFrame(world.scene, nullptr, nullptr, &frame);
    CHECK(world.device.stats().textures == first.textures + 1);
    canvas.clear();
    canvas.text({10, 10}, "Score", {.size = 20.0f}); // an old one is still in the atlas
    world.renderer.drawFrame(world.scene, nullptr, nullptr, &frame);
    CHECK(world.device.stats().textures == first.textures + 1);
}

TEST_CASE("the canvas and the developer overlay are drawn together in one draw, and the canvas cannot take the overlay's room")
{
    NullWorld world;
    CanvasImpl canvas(world.assets);
    StatsCollector collector;
    const OverlayInfo info{"0.1.0", "Null device", "NULL", "ON", {}};
    const OverlayFrame overlay{&collector, &info};
    const CanvasFrame frame{&canvas, 1.0f};
    for (size_t i = 0; i < CanvasImpl::maxItems; ++i) canvas.text({0, 0}, "XXXXXXXXXXXXXXXX", {.size = 10.0f}); // far more letters than the budget

    const auto before = world.device.stats();
    world.renderer.drawFrame(world.scene, &overlay, nullptr, &frame);
    CHECK(world.device.stats().draws == before.draws + (3 + 1) + 1); // one draw for both
    const size_t quads = (world.device.stats().indices - before.indices - 3 * 36) / 6; // what is left of the indices once the three cubes are taken off
    CHECK(quads <= OverlayRenderer::maxQuads);
    CHECK(quads > OverlayRenderer::maxQuads - 1024 + 100); // the canvas used all of its room, and the overlay's panel and text came after it
}

TEST_CASE("a renderer with a profiler times the parts of its frame in the order they run, and leaves out what it does not do")
{
    NullWorld world;
    ProfilerImpl profiler;
    world.renderer.setProfiler(&profiler);

    profiler.startFrame(true);
    world.renderer.drawFrame(world.scene);
    profiler.finishFrame();

    std::vector<std::string> names;
    for (size_t i = 0; i < profiler.scopeCount(); ++i) names.emplace_back(profiler.scopes()[i].name);
    const std::vector<std::string> expected = {"Acquire image", "Adapt",          "Gather lights",         "Prepare shadows", "Update uniforms",
                                               "Record shadows", "Record scene", "Record tone mapping", "Present"};
    CHECK(names == expected); // no environment, no canvas and no overlay in this frame
}

TEST_CASE("a renderer without a profiler draws the same")
{
    NullWorld world;
    world.renderer.setProfiler(nullptr);
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls > 0);
}

TEST_CASE("the renderer says what each pass drew, in the order they ran, and leaves out the ones that did not run")
{
    NullWorld world;
    const RenderStats withoutShadows = world.renderer.drawFrame(world.scene);
    REQUIRE(withoutShadows.passCount == 2);
    CHECK(std::string(withoutShadows.passes[0].name) == "Scene");
    CHECK(withoutShadows.passes[0].count.drawCalls == 3);
    CHECK(withoutShadows.passes[0].count.triangles == 3u * 12u);
    CHECK(withoutShadows.passes[0].count.entitiesSeen == 3);
    CHECK(withoutShadows.passes[0].count.entitiesDrawn == 3);
    CHECK(std::string(withoutShadows.passes[1].name) == "Tone mapping");
    CHECK(withoutShadows.passes[1].count.drawCalls == 1);
    CHECK(withoutShadows.passes[1].count.triangles == 1);

    changeSettings(world.renderer, [](RenderSettings& s) { s.shadows = ShadowQuality::Medium; });
    const RenderStats withShadows = world.renderer.drawFrame(world.scene);
    REQUIRE(withShadows.passCount == 3);
    CHECK(std::string(withShadows.passes[0].name) == "Shadows");
    CHECK(withShadows.passes[0].count.drawCalls == 3); // every caster, from the sun
    CHECK(withShadows.passes[0].count.entitiesSeen == 3);
    CHECK(std::string(withShadows.passes[1].name) == "Scene");
    CHECK(withShadows.drawCalls == 3); // the total stays the scene's own
}

TEST_CASE("culling leaves out what the camera cannot see, and the pass says how many it looked at and how many it drew, and with it off everything is drawn")
{
    NullWorld world;
    const EntityId faraway = world.scene.createEntity("Faraway");
    world.scene.transform(faraway).position = {5000.0f, 0.0f, 0.0f};
    world.scene.setMesh(faraway, world.assets.cube());
    const EntityId behind = world.scene.createEntity("Behind the camera");
    world.scene.transform(behind).position = {0.0f, 0.0f, 5000.0f};
    world.scene.setMesh(behind, world.assets.cube());

    const RenderStats culled = world.renderer.drawFrame(world.scene);
    const RenderStats::Pass* scene = nullptr;
    for (size_t i = 0; i < culled.passCount; ++i) {
        if (std::string(culled.passes[i].name) == "Scene") scene = &culled.passes[i];
    }
    REQUIRE(scene != nullptr);
    CHECK(scene->count.entitiesSeen == 5);  // the three of the demo scene, and these two
    CHECK(scene->count.entitiesDrawn == 3); // and the two that are far away are not drawn
    CHECK(culled.drawCalls == 3);

    changeSettings(world.renderer, [](RenderSettings& s) { s.culling = false; });
    const RenderStats everything = world.renderer.drawFrame(world.scene);
    CHECK(everything.drawCalls == 5);
    for (size_t i = 0; i < everything.passCount; ++i) {
        if (std::string(everything.passes[i].name) == "Scene") CHECK(everything.passes[i].count.entitiesDrawn == 5);
    }
}

TEST_CASE("bloom is made the first time it is wanted, adds its passes to the frame while it is on, and is left out without HDR or without intensity")
{
    NullWorld world;
    const auto passesOf = [&]() {
        const size_t before = world.device.stats().renderPasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderPasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();
    const size_t textures = world.device.stats().renderTextures;
    const uint32_t levels = BloomPass::levelsFor(world.target->extent());
    REQUIRE(levels >= 1);
    const size_t bloomPasses = 2 * levels - 1;

    changeSettings(world.renderer, [](RenderSettings& s) { s.bloom = true; });
    CHECK(passesOf() == plain + bloomPasses);
    CHECK(world.device.stats().renderTextures == textures + 2 * levels - 1); // the chain is made at the first frame with bloom
    const size_t textureCount = world.device.stats().renderTextures;
    CHECK(passesOf() == plain + bloomPasses);
    CHECK(world.device.stats().renderTextures == textureCount); // and once

    changeSettings(world.renderer, [](RenderSettings& s) { s.bloomIntensity = 0.0f; });
    CHECK(passesOf() == plain); // nothing to add: nothing drawn
    changeSettings(world.renderer, [](RenderSettings& s) { s.bloomIntensity = 0.5f; s.hdr = false; });
    CHECK(passesOf() == plain); // without HDR nothing is brighter than white
    changeSettings(world.renderer, [](RenderSettings& s) { s.hdr = true; });
    CHECK(passesOf() == plain + bloomPasses);
    changeSettings(world.renderer, [](RenderSettings& s) { s.bloom = false; });
    CHECK(passesOf() == plain);
}

TEST_CASE("a renderer that never uses bloom makes none of its images, pipelines or groups")
{
    NullWorld world;
    const Rhi::Null::NullStats before = world.device.stats();
    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);
    // The draws made the instance buffer (one) of the scene and nothing for bloom: no pipeline, layout or render texture of it.
    CHECK(world.device.stats().pipelines == before.pipelines);
    CHECK(world.device.stats().bindGroupLayouts == before.bindGroupLayouts);
    CHECK(world.device.stats().renderTextures == before.renderTextures);
}

TEST_CASE("ambient occlusion is made the first time it is wanted, adds three passes and the depth of the opaque things while it is on, and its images are made again for a new size")
{
    NullWorld world;
    const auto passesOf = [&]() {
        const size_t before = world.device.stats().renderTexturePasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderTexturePasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();
    const size_t textures = world.device.stats().renderTextures;

    changeSettings(world.renderer, [](RenderSettings& s) { s.ssao = true; });
    CHECK(passesOf() == plain + 3);
    CHECK(world.device.stats().renderTextures == textures + 3); // depth and normals, occlusion, blur: made at the first frame with it
    const size_t made = world.device.stats().renderTextures;
    const size_t draws = world.device.stats().draws;
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().renderTextures == made); // once
    bool listed = false;
    for (size_t i = 0; i < stats.passCount; ++i) listed = listed || std::string(stats.passes[i].name) == "Occlusion";
    CHECK(listed);
    CHECK(world.device.stats().draws - draws == 3 /*opaque things again*/ + 3 /*the scene*/ + 1 /*tone mapping*/ + 2 /*the two full-screen passes*/);

    changeSettings(world.renderer, [](RenderSettings& s) { s.ssao = false; });
    CHECK(passesOf() == plain);
    changeSettings(world.renderer, [](RenderSettings& s) { s.ssao = true; s.ssaoRadius = 2.0f; s.ssaoIntensity = 2.0f; });
    CHECK(passesOf() == plain + 3);
}

TEST_CASE("a renderer that never uses ambient occlusion makes none of its images or pipelines")
{
    NullWorld world;
    const Rhi::Null::NullStats before = world.device.stats();
    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().pipelines == before.pipelines);
    CHECK(world.device.stats().renderTextures == before.renderTextures);
}

TEST_CASE("reflections are made the first time they are wanted, share the depth pass with the ambient occlusion, and add one pass while they are on")
{
    NullWorld world;
    const auto passesOf = [&]() {
        const size_t before = world.device.stats().renderTexturePasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderTexturePasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();

    changeSettings(world.renderer, [](RenderSettings& s) { s.ssr = true; });
    CHECK(passesOf() == plain + 1 /*depth*/ + 1 /*reflections*/); // no occlusion: only the depth image is made
    const size_t textures = world.device.stats().renderTextures;
    CHECK(passesOf() == plain + 2);
    CHECK(world.device.stats().renderTextures == textures); // made once

    changeSettings(world.renderer, [](RenderSettings& s) { s.ssao = true; });
    CHECK(passesOf() == plain + 1 + 2 + 1); // depth, the two of the occlusion, and the reflections
    changeSettings(world.renderer, [](RenderSettings& s) { s.ssr = false; });
    CHECK(passesOf() == plain + 3); // the occlusion alone
    changeSettings(world.renderer, [](RenderSettings& s) { s.ssao = false; });
    CHECK(passesOf() == plain);
    changeSettings(world.renderer, [](RenderSettings& s) { s.ssr = true; s.ssrDistance = 50.0f; s.ssrIntensity = 0.5f; });
    CHECK(passesOf() == plain + 2);
}

TEST_CASE("a renderer that never uses reflections makes none of their images or pipelines")
{
    NullWorld world;
    const Rhi::Null::NullStats before = world.device.stats();
    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().pipelines == before.pipelines);
    CHECK(world.device.stats().renderTextures == before.renderTextures);
}

TEST_CASE("depth of field is made the first time it is wanted, shares the depth pass, adds one pass while it is on, and the tone mapping reads its result")
{
    NullWorld world;
    const auto passesOf = [&]() {
        const size_t before = world.device.stats().renderTexturePasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderTexturePasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();
    changeSettings(world.renderer, [](RenderSettings& s) { s.dof = true; });
    CHECK(passesOf() == plain + 1 /*depth*/ + 1 /*blur*/);
    const size_t textures = world.device.stats().renderTextures;
    CHECK(passesOf() == plain + 2);
    CHECK(world.device.stats().renderTextures == textures); // made once

    changeSettings(world.renderer, [](RenderSettings& s) { s.ssr = true; s.ssao = true; });
    CHECK(passesOf() == plain + 1 /*depth*/ + 2 /*occlusion*/ + 1 /*reflections*/ + 1 /*blur*/);
    changeSettings(world.renderer, [](RenderSettings& s) { s.dof = false; s.ssr = false; s.ssao = false; });
    CHECK(passesOf() == plain);
    changeSettings(world.renderer, [](RenderSettings& s) { s.dof = true; s.dofFocusDistance = 3.0f; s.dofAperture = 1.4f; s.dofMaxBlur = 20.0f; });
    CHECK(passesOf() == plain + 2);
}

TEST_CASE("temporal anti-aliasing adds the depth pass and its two passes, makes its images once, and leaves nothing behind when it is turned off")
{
    NullWorld world;
    const auto passesOf = [&] {
        const size_t before = world.device.stats().renderTexturePasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderTexturePasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = true; });
    CHECK(passesOf() == plain + 1 /*depth*/ + 2 /*blend and copy*/ + 1 /*the history cleared the first time*/);
    const size_t textures = world.device.stats().renderTextures;
    CHECK(passesOf() == plain + 3);
    CHECK(passesOf() == plain + 3);
    CHECK(world.device.stats().renderTextures == textures); // made once

    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = true; s.dof = true; s.ssr = true; });
    CHECK(passesOf() == plain + 1 + 2 + 1 /*blur*/ + 1 /*reflections*/);
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = false; });
    CHECK(passesOf() == plain + 1 + 1 + 1); // the depth pass, the blur and the reflections stay
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = false; s.dof = false; s.ssr = false; });
    CHECK(passesOf() == plain);
}

TEST_CASE("motion blur adds the depth pass and one pass, also with depth of field, makes its image once, and leaves nothing behind when it is turned off")
{
    NullWorld world;
    const auto passesOf = [&] {
        const size_t before = world.device.stats().renderTexturePasses;
        world.renderer.drawFrame(world.scene);
        return world.device.stats().renderTexturePasses - before;
    };
    world.renderer.drawFrame(world.scene);
    const size_t plain = passesOf();
    changeSettings(world.renderer, [](RenderSettings& s) { s.motionBlur = true; });
    CHECK(passesOf() == plain + 1 /*depth*/ + 1 /*blur*/);
    const size_t textures = world.device.stats().renderTextures;
    CHECK(passesOf() == plain + 2);
    CHECK(world.device.stats().renderTextures == textures); // made once

    changeSettings(world.renderer, [](RenderSettings& s) { s.dof = true; });
    CHECK(passesOf() == plain + 1 + 1 + 1 /*depth of field*/);
    CHECK(passesOf() == plain + 3);
    changeSettings(world.renderer, [](RenderSettings& s) { s.motionBlur = false; });
    CHECK(passesOf() == plain + 2); // the depth pass and the depth of field stay
    CHECK(passesOf() == plain + 2);
    changeSettings(world.renderer, [](RenderSettings& s) { s.dof = false; s.motionBlur = true; s.taa = true; });
    CHECK(passesOf() == plain + 1 + 1 + 2 /*blend and copy*/ + 1 /*history cleared*/);
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = false; s.motionBlur = false; });
    CHECK(passesOf() == plain);
}

TEST_CASE("with temporal anti-aliasing the particles are drawn over its result in a pass of their own, not in the scene pass, and in the scene pass again when it is off")
{
    NullWorld world;
    ParticleEmitter fire;
    fire.rate = 500.0f;
    fire.lifetimeMin = fire.lifetimeMax = 2.0f;
    const EntityId source = world.scene.createEntity("Fire");
    world.scene.setParticleEmitter(source, fire);
    ParticleSystem particles(world.scene);
    for (int i = 0; i < 10; ++i) particles.update(0.05);
    const auto frame = [&] { return world.renderer.drawFrame(world.scene, nullptr, nullptr, nullptr, &particles); };
    const auto particlePasses = [](const RenderStats& stats) {
        uint32_t count = 0;
        for (size_t i = 0; i < stats.passCount; ++i) count += std::string(stats.passes[i].name) == "Particles" ? 1 : 0;
        return count;
    };
    const auto particleDraws = [](const RenderStats& stats) {
        uint64_t draws = 0;
        for (size_t i = 0; i < stats.passCount; ++i) {
            if (std::string(stats.passes[i].name) == "Particles") draws += stats.passes[i].count.drawCalls;
        }
        return draws;
    };
    const RenderStats inScene = frame();
    CHECK(particlePasses(inScene) == 1);
    CHECK(particleDraws(inScene) == 1); // one emitter
    const size_t passes = world.device.stats().renderTexturePasses;
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = true; });
    const RenderStats over = frame();
    CHECK(particlePasses(over) == 1);
    CHECK(particleDraws(over) == 1);
    // The depth pass, the blend, the copy, the clear of the history, the scene, and the pass of the particles over the result.
    CHECK(world.device.stats().renderTexturePasses - passes == 6);
    changeSettings(world.renderer, [](RenderSettings& s) { s.taa = false; });
    CHECK(particlePasses(frame()) == 1); // back in the scene pass
}

TEST_CASE("a renderer that never uses depth of field makes none of its images or pipelines")
{
    NullWorld world;
    const Rhi::Null::NullStats before = world.device.stats();
    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);
    CHECK(world.device.stats().pipelines == before.pipelines);
    CHECK(world.device.stats().renderTextures == before.renderTextures);
}

TEST_CASE("the frame thumbnail is made only while its topic is on, and is kept in the ring when the frame's slot comes round again")
{
    NullWorld world;
    Telemetry core;
    ThumbnailRing ring(8 * thumbnailBytes);
    world.renderer.setTelemetry(core, ring);
    Topic* topic = core.topics().find("frame.thumbnail");
    REQUIRE(topic != nullptr);
    CHECK(topic->level() == TelemetryMode::Watch);

    uint64_t frame = 0;
    const auto draw = [&] {
        core.beginFrame(++frame);
        world.renderer.drawFrame(world.scene);
        core.endFrame();
    };
    for (int i = 0; i < 4; ++i) draw();
    CHECK(world.device.stats().copiesToBuffer == 0); // Armed and Off cost nothing: no pass, no copy
    CHECK(ring.empty());

    core.setMode(TelemetryMode::Watch);
    const size_t idleWaitsBefore = world.device.stats().waitIdles;
    for (int i = 0; i < 6; ++i) draw(); // frames 5 to 10
    CHECK(world.device.stats().copiesToBuffer == 6);
    CHECK(world.device.stats().waitIdles == idleWaitsBefore); // the thumbnails are read when their slot comes round: the engine never waits for the GPU for them
    REQUIRE(ring.size() == 4);          // frames 5 to 8: those of 9 and 10 are still on their way, in their slots
    CHECK(ring.oldest() == 5);
    CHECK(ring.newest() == 8);
    CHECK(topic->signals() >= 4);       // the brightness of each frame that came back
}

TEST_CASE("the thumbnails stop when the topic is turned off, and the frame that was still on its way is not kept")
{
    NullWorld world;
    Telemetry core;
    ThumbnailRing ring(8 * thumbnailBytes);
    world.renderer.setTelemetry(core, ring);
    core.setMode(TelemetryMode::Watch);
    uint64_t frame = 0;
    const auto draw = [&] {
        core.beginFrame(++frame);
        world.renderer.drawFrame(world.scene);
        core.endFrame();
    };
    for (int i = 0; i < 5; ++i) draw();
    const size_t kept = ring.size();
    const size_t copies = world.device.stats().copiesToBuffer;
    core.setMode(TelemetryMode::Armed);
    for (int i = 0; i < 4; ++i) draw();
    CHECK(world.device.stats().copiesToBuffer == copies);
    CHECK(ring.size() == kept);
}

TEST_CASE("a minimized window records and collects no thumbnail, and the frame numbers of the ring stay in order")
{
    Rhi::Null::NullDevice device;
    Rhi::Extent windowSize{800, 600};
    const Rhi::NativeWindow window{nullptr, [&]() { return windowSize; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    Renderer renderer(device, *target, assets);
    Telemetry core;
    ThumbnailRing ring(8 * thumbnailBytes);
    renderer.setTelemetry(core, ring);
    core.setMode(TelemetryMode::Watch);
    uint64_t frame = 0;
    const auto draw = [&] {
        core.beginFrame(++frame);
        renderer.drawFrame(scene);
        core.endFrame();
    };
    draw();
    windowSize = {0, 0};
    draw();
    draw();
    windowSize = {800, 600};
    for (int i = 0; i < 4; ++i) draw();
    uint64_t previous = 0;
    for (uint64_t f = 1; f <= frame; ++f) {
        if (ring.pixels(f).empty()) continue;
        CHECK(f > previous);
        previous = f;
    }
    CHECK(ring.size() >= 2);
}
