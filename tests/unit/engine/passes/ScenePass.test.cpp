// Tests of ScenePass: the picture of the world, drawn into an image the tone mapping reads afterwards.
#include <doctest/doctest.h>

#include <lens/core/Shapes.hpp>
#include "engine/scene/EntitySystem.hpp"
#include "engine/frame/FrameUniforms.hpp"
#include "engine/frame/CameraMath.hpp"
#include "engine/passes/ScenePass.hpp"
#include "engine/passes/ShadowPass.hpp"
#include "rhi/null/NullDevice.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    constexpr Rhi::Extent smallImage{64, 48};

    // A device, assets, a scene, the layout and group of set 0 (what the frame gives the pass), and a command list to record into.
    struct Fixture {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        ShadowPass shadow{device, 2};
        std::unique_ptr<Rhi::RenderTexture> emptyCube;
        std::unique_ptr<Rhi::RenderTexture> occlusion; // one white pixel: no ambient occlusion
        std::unique_ptr<Rhi::Texture> probes;          // one empty pixel: no light probes
        std::unique_ptr<Rhi::BindGroupLayout> layout;
        std::unique_ptr<Rhi::Buffer> uniforms;
        std::unique_ptr<Rhi::BindGroup> group;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget(smallImage);
        bool bindingsReadable{false};

        Fixture()
        {
            const Rhi::ShaderStage both = Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment;
            layout = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, both},
                                                    {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                    {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                    {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                    {4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                    {5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                    {6, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
            Rhi::RenderTextureDesc cube;
            cube.cube = true;
            cube.colorFormat = Rhi::Format::Rgba16Float;
            cube.extent = {1, 1};
            emptyCube = device.createRenderTexture(cube);
            Rhi::RenderTextureDesc white;
            white.colorFormat = Rhi::Format::Rgba8Unorm;
            white.extent = {1, 1};
            occlusion = device.createRenderTexture(white);
            const uint8_t noProbe[4] = {0, 0, 0, 0};
            probes = device.createTexture({1, 1, Rhi::Format::Rgba8Unorm, 1, {}}, noProbe);
            uniforms = device.createBuffer({sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
            const Rhi::BindGroupEntry entries[] = {{0, uniforms.get(), nullptr}, {1, nullptr, &shadow.map()}, {2, nullptr, emptyCube.get()}, {3, nullptr, emptyCube.get()}, {4, nullptr, occlusion.get()}, {5, nullptr, probes.get()}};
            group = device.createBindGroup(*layout, entries);
        }

        std::unique_ptr<ScenePass> makePass(const RenderSettings& settings = {})
        {
            return std::make_unique<ScenePass>(device, assets, *layout, 2, smallImage, settings);
        }
        EntityId addCube(MaterialHandle material = {})
        {
            const EntityId entity = scene.createEntity("Cube");
            scene.setMesh(entity, assets.cube(), material);
            return entity;
        }
        // Records the pass in one frame.
        ScenePass::Drawn record(ScenePass& pass, bool sky = false, const std::vector<DebugVertex>* lines = nullptr, const Frustum* frustum = nullptr, bool instancing = true, const LodView& lod = {})
        {
            Rhi::CommandList* commandList = target->beginFrame();
            REQUIRE(commandList != nullptr);
            if (!bindingsReadable) { // what set 0 binds has been drawn into before the scene reads it, as the renderer's frame does
                shadow.record(*commandList, ShadowQuality::Off, 0);
                for (uint32_t face = 0; face < 6; ++face) {
                    commandList->beginRendering(*emptyCube, face, 0, {});
                    commandList->endRendering();
                }
                commandList->beginRendering(*occlusion, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
                commandList->endRendering();
                bindingsReadable = true;
            }
            const ScenePass::Drawn drawn = pass.record(*commandList, scene, {0, *group, {0, 0, 5}, sky, frustum, instancing, lines, nullptr, 0, false, lod});
            target->endFrame();
            return drawn;
        }
    };

} // namespace

TEST_CASE("the pass draws into an image of its own, the size of the target, in HDR")
{
    Fixture f;
    const auto pass = f.makePass();
    CHECK(pass->image().extent() == smallImage);
    CHECK(pass->image().colorFormat() == Rhi::Format::Rgba16Float);
    CHECK(pass->image().samples() == 1);
}

TEST_CASE("without HDR the image is 8 bits, and with anti-aliasing it has the samples")
{
    Fixture f;
    RenderSettings settings;
    settings.hdr = false;
    settings.samples = 4;
    const auto pass = f.makePass(settings);
    CHECK(pass->image().colorFormat() == Rhi::Format::Rgba8Srgb);
    CHECK(pass->image().samples() == 4);
}

TEST_CASE("nothing is made again while the size and the settings stay the same")
{
    Fixture f;
    const auto pass = f.makePass();
    const Rhi::Null::NullStats before = f.device.stats();

    CHECK_FALSE(pass->adapt(smallImage, RenderSettings{}));
    CHECK(f.device.stats().renderTextures == before.renderTextures);
    CHECK(f.device.stats().pipelines == before.pipelines);
}

TEST_CASE("a new size makes the image again, but not the pipelines")
{
    Fixture f;
    const auto pass = f.makePass();
    const Rhi::Null::NullStats before = f.device.stats();

    CHECK(pass->adapt({128, 96}, RenderSettings{}));
    CHECK(pass->image().extent() == Rhi::Extent{128, 96});
    CHECK(f.device.stats().renderTextures == before.renderTextures + 1);
    CHECK(f.device.stats().pipelines == before.pipelines);
}

TEST_CASE("a new sample count or format makes the image and the pipelines again")
{
    Fixture f;
    const auto pass = f.makePass();
    Rhi::Null::NullStats before = f.device.stats();

    RenderSettings settings;
    settings.samples = 4;
    CHECK(pass->adapt(smallImage, settings));
    CHECK(pass->image().samples() == 4);
    CHECK(f.device.stats().pipelines == before.pipelines + 5); // opaque and blended, each culled or double-sided, and the sky

    before = f.device.stats();
    settings.hdr = false;
    CHECK(pass->adapt(smallImage, settings));
    CHECK(pass->image().colorFormat() == Rhi::Format::Rgba8Srgb);
    CHECK(f.device.stats().pipelines == before.pipelines + 5);
}

TEST_CASE("every mesh with a place is drawn, and the pass says how much")
{
    Fixture f;
    const auto pass = f.makePass();
    f.addCube();
    f.addCube();
    f.scene.createEntity("No mesh at all");

    f.record(*pass, false, nullptr, nullptr, false); // the first frame also makes the bound textures readable (see the fixture); one draw for each object: instancing is off
    const size_t passesBefore = f.device.stats().renderTexturePasses;
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, nullptr, false);
    CHECK(drawn.drawCalls == 2);
    CHECK(drawn.triangles == 2u * 12u); // a cube has 12 triangles
    CHECK(f.device.stats().renderTexturePasses == passesBefore + 1); // one pass into the scene image
}

TEST_CASE("blended things are drawn too, after the opaque ones, and the sky and debug lines add one draw each")
{
    Fixture f;
    const auto pass = f.makePass();
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    f.addCube(f.assets.addMaterial(glass, "glass"));
    f.addCube();

    CHECK(f.record(*pass).drawCalls == 2);
    const size_t unindexedWithout = f.device.stats().unindexedDraws;

    f.record(*pass, true); // the sky is a triangle with no vertex data
    CHECK(f.device.stats().unindexedDraws == unindexedWithout + 1);

    const std::vector<DebugVertex> lines(2);
    const size_t before = f.device.stats().unindexedDraws;
    f.record(*pass, false, &lines);
    CHECK(f.device.stats().unindexedDraws == before + 1); // one draw for all the lines
}

TEST_CASE("a single debug vertex is not a line, and draws nothing")
{
    Fixture f;
    const auto pass = f.makePass();
    const std::vector<DebugVertex> one(1);
    f.record(*pass, false, &one);
    CHECK(f.device.stats().unindexedDraws == 0);
}

TEST_CASE("a mesh that was released is not drawn, and a released material is drawn with the default one")
{
    Fixture f;
    const auto pass = f.makePass();
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle shape = f.assets.addMesh(triangle);
    const MaterialHandle paint = f.assets.addMaterial(MaterialDesc{}, "paint");
    f.scene.setMesh(f.scene.createEntity("Gone mesh"), shape);
    f.addCube(paint);

    CHECK(f.record(*pass).drawCalls == 2);
    f.assets.dropMesh(shape);
    f.assets.dropMaterial(paint);
    CHECK(f.record(*pass).drawCalls == 1);
}

TEST_CASE("the pass counts the entities it looked at and the ones it drew, and leaves out one whose mesh was released")
{
    Fixture f;
    const auto pass = f.makePass();
    f.addCube();
    f.addCube();
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    f.addCube(f.assets.addMaterial(glass, "glass"));
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle gone = f.assets.addMesh(triangle);
    f.scene.setMesh(f.scene.createEntity("Released"), gone);
    f.assets.dropMesh(gone);

    f.record(*pass, false, nullptr, nullptr, false); // the first frame also makes the bound textures readable
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, nullptr, false);
    CHECK(drawn.entitiesSeen == 3);  // the released mesh is not an entity to look at
    CHECK(drawn.entitiesDrawn == 3); // glass is drawn too, after the others
    CHECK(drawn.drawCalls == 3);
}

namespace {

    // The frustum of a camera at (0, 0, 5) looking at the origin, 60 degrees, from 0.5 to 50 away, as in the pass fixture's frames.
    Frustum viewFromTheFront()
    {
        Camera camera;
        camera.position = {0, 0, 5};
        camera.target = {0, 0, 0};
        camera.fovY = Angle::degrees(60.0f);
        camera.nearPlane = 0.5f;
        camera.farPlane = 50.0f;
        return Frustum(camera.projection(16.0f / 9.0f) * camera.view());
    }

} // namespace

TEST_CASE("with a frustum, what is entirely outside the view is not drawn at all, and the pass says how many it looked at and how many it drew")
{
    Fixture f;
    const auto pass = f.makePass();
    const EntityId inView = f.addCube();
    const EntityId behind = f.addCube();
    const EntityId farSide = f.addCube();
    const EntityId tooFar = f.addCube();
    const EntityId above = f.addCube();
    f.scene.transform(inView).position = {0, 0, 0};
    f.scene.transform(behind).position = {0, 0, 20};      // behind the camera
    f.scene.transform(farSide).position = {100, 0, 0};    // far to the right
    f.scene.transform(tooFar).position = {0, 0, -500};    // beyond the far plane
    f.scene.transform(above).position = {0, 100, 0};
    const Frustum frustum = viewFromTheFront();

    f.record(*pass, false, nullptr, &frustum, false); // the first frame also makes the bound textures readable
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, &frustum, false);
    CHECK(drawn.entitiesSeen == 5);
    CHECK(drawn.entitiesDrawn == 1);
    CHECK(drawn.drawCalls == 1);
    CHECK(drawn.triangles == 12u);

    const ScenePass::Drawn everything = f.record(*pass, false, nullptr, nullptr, false); // no frustum: all of them
    CHECK(everything.entitiesSeen == 5);
    CHECK(everything.entitiesDrawn == 5);
    CHECK(everything.drawCalls == 5);
}

TEST_CASE("a thing that is partly in the view is drawn, whatever is in the middle of it, and so is one so big that the camera is inside it")
{
    Fixture f;
    const auto pass = f.makePass();
    const EntityId edge = f.addCube();
    f.scene.transform(edge).position = {7.4f, 0, 0};      // at 5 away the view reaches about 5.1 to the right: its middle is outside, its near edge is in
    f.scene.transform(edge).scale = {6.0f, 1.0f, 1.0f};
    const EntityId huge = f.addCube();
    f.scene.transform(huge).position = {0, 0, 5};         // the camera is inside it
    f.scene.transform(huge).scale = Vec3{40.0f};
    const Frustum frustum = viewFromTheFront();
    f.record(*pass, false, nullptr, &frustum);
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, &frustum);
    CHECK(drawn.entitiesDrawn == 2);
}

TEST_CASE("a thing that is turned or scaled is tested as it is placed: a long thin thing along the view is in it")
{
    Fixture f;
    const auto pass = f.makePass();
    const EntityId pole = f.addCube();
    f.scene.transform(pole).position = {30, 0, 0};                       // far to the side...
    f.scene.transform(pole).scale = {1.0f, 1.0f, 200.0f};                // ...and very long: it reaches from -70 to 130 along z, across the view
    const EntityId turned = f.addCube();
    f.scene.transform(turned).position = {45, 0, 0};
    f.scene.transform(turned).scale = {80.0f, 1.0f, 1.0f};               // 80 wide along x before it is turned
    f.scene.transform(turned).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY()); // and then it is long along z, at x = 45
    const EntityId far = f.addCube();
    f.scene.transform(far).position = {400, 0, 0};
    const Frustum frustum = viewFromTheFront();
    f.record(*pass, false, nullptr, &frustum);
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, &frustum);
    // The view is 1.03 times the distance from the camera wide on each side (60 degrees up and down, 16:9), and 50 deep. The pole, at x = 30, is 30 wide at 29 away and it runs along z, so where it is 29 to
    // 45 from the camera the view reaches 30 to 46 to the side: it is inside there. The slab at x = 45, turned to run along z, has its inner edge at 44.5: at 45 away the view reaches 46.2, so it is
    // inside too, just. The cube at x = 400 is nowhere near.
    CHECK(drawn.entitiesSeen == 3);
    CHECK(drawn.entitiesDrawn == 2);
}

TEST_CASE("blended things outside the view are left out too, and the ones in it are still drawn after the opaque ones")
{
    Fixture f;
    const auto pass = f.makePass();
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    const MaterialHandle pane = f.assets.addMaterial(glass, "pane");
    const EntityId visibleGlass = f.addCube(pane);
    const EntityId hiddenGlass = f.addCube(pane);
    f.scene.transform(hiddenGlass).position = {0, 0, 30};
    const EntityId opaque = f.addCube();
    static_cast<void>(visibleGlass);
    static_cast<void>(opaque);
    const Frustum frustum = viewFromTheFront();
    f.record(*pass, false, nullptr, &frustum);
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, &frustum);
    CHECK(drawn.entitiesSeen == 3);
    CHECK(drawn.entitiesDrawn == 2); // the glass that is in view, and the opaque cube
}

TEST_CASE("the sky and the debug lines are drawn whatever the frustum leaves out")
{
    Fixture f;
    const auto pass = f.makePass();
    const EntityId behind = f.addCube();
    f.scene.transform(behind).position = {0, 0, 30};
    const Frustum frustum = viewFromTheFront();
    f.record(*pass, false, nullptr, &frustum);
    const size_t unindexedBefore = f.device.stats().unindexedDraws;
    const std::vector<DebugVertex> lines(2);
    const ScenePass::Drawn drawn = f.record(*pass, true, &lines, &frustum);
    CHECK(drawn.entitiesDrawn == 0);                                         // the only cube is behind the camera
    CHECK(f.device.stats().unindexedDraws == unindexedBefore + 2);           // and still the sky and the lines
}

TEST_CASE("objects that share a mesh and a material are drawn in one call, and each other kind in a call of its own")
{
    Fixture f;
    const auto pass = f.makePass();
    MaterialDesc red;
    red.baseColor = {1, 0, 0, 1};
    const MaterialHandle redHandle = f.assets.addMaterial(red, "red");
    for (int i = 0; i < 5; ++i) f.addCube();           // the default material
    for (int i = 0; i < 3; ++i) f.addCube(redHandle);  // another material: another group

    f.record(*pass);
    const size_t instancesBefore = f.device.stats().instances;
    const ScenePass::Drawn drawn = f.record(*pass);
    CHECK(drawn.drawCalls == 2);
    CHECK(drawn.entitiesDrawn == 8);
    CHECK(drawn.triangles == 8u * 12u); // every instance counts its triangles
    CHECK(f.device.stats().instances - instancesBefore == 8); // the instances the device was asked to draw: one for each object
}

TEST_CASE("with instancing off every object has a draw call of its own, and the picture data is the same")
{
    Fixture f;
    const auto pass = f.makePass();
    for (int i = 0; i < 6; ++i) f.addCube();
    f.record(*pass, false, nullptr, nullptr, false);
    const ScenePass::Drawn off = f.record(*pass, false, nullptr, nullptr, false);
    const ScenePass::Drawn on = f.record(*pass);
    CHECK(off.drawCalls == 6);
    CHECK(on.drawCalls == 1);
    CHECK(off.entitiesDrawn == on.entitiesDrawn);
    CHECK(off.triangles == on.triangles);
}

TEST_CASE("what is blended is not grouped: it is drawn one by one, farthest first, after the opaque groups")
{
    Fixture f;
    const auto pass = f.makePass();
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    const MaterialHandle glassHandle = f.assets.addMaterial(glass, "glass");
    for (int i = 0; i < 4; ++i) f.addCube();
    for (int i = 0; i < 3; ++i) f.scene.transform(f.addCube(glassHandle)).position = {0, 0, -static_cast<float>(i) - 1.0f};

    f.record(*pass);
    const ScenePass::Drawn drawn = f.record(*pass);
    CHECK(drawn.drawCalls == 1 + 3); // one group of opaque cubes, three panes of glass
    CHECK(drawn.entitiesDrawn == 7);
}

TEST_CASE("a frame with more instances than the buffer holds makes a bigger buffer, once")
{
    Fixture f;
    const auto pass = f.makePass();
    for (int i = 0; i < 300; ++i) f.addCube();
    f.record(*pass);
    const size_t buffers = f.device.stats().buffers;
    const size_t bytes = f.device.stats().bytesInUse;
    const ScenePass::Drawn drawn = f.record(*pass);
    CHECK(drawn.drawCalls == 1);
    CHECK(drawn.entitiesDrawn == 300);
    f.record(*pass);
    f.record(*pass);
    CHECK(f.device.stats().buffers >= buffers);
    CHECK(f.device.stats().bytesInUse >= bytes);
    const size_t settledBuffers = f.device.stats().buffers;
    f.record(*pass);
    f.record(*pass);
    CHECK(f.device.stats().buffers == settledBuffers); // a steady scene makes no more buffers
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("once its lists and its buffer have their room, recording the scene allocates nothing, instanced or not")
{
    for (const bool instancing : {true, false}) {
        Fixture f;
        const auto pass = f.makePass();
        MaterialDesc red;
        red.baseColor = {1, 0, 0, 1};
        MaterialDesc glass;
        glass.alphaMode = AlphaMode::Blend;
        const MaterialHandle redHandle = f.assets.addMaterial(red, "red");
        const MaterialHandle glassHandle = f.assets.addMaterial(glass, "glass");
        for (int i = 0; i < 200; ++i) f.addCube(i % 3 == 0 ? redHandle : (i % 7 == 0 ? glassHandle : MaterialHandle{}));

        f.record(*pass, false, nullptr, nullptr, instancing); // the lists grow and the buffers are made
        f.record(*pass, false, nullptr, nullptr, instancing);
        Rhi::CommandList* commandList = f.target->beginFrame();
        REQUIRE(commandList != nullptr);
        const AllocationTotals before = allocationTotals();
        static_cast<void>(pass->record(*commandList, f.scene, {0, *f.group, {0, 0, 5}, false, nullptr, instancing, nullptr}));
        const AllocationTotals after = allocationTotals();
        f.target->endFrame();
        CHECK(after.allocations == before.allocations);
    }
}
#endif

TEST_CASE("a mesh with coarser levels is drawn with fewer triangles as it goes away, and in full when levels of detail are off")
{
    Fixture f;
    MeshData data = makeCube();
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 18), 0.02f}); // 6 triangles of the cube's 12
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 6), 0.2f});   // 2
    const MeshHandle mesh = f.assets.addMesh(data, "levelled");
    const EntityId entity = f.scene.createEntity("Thing");
    f.scene.setMesh(entity, mesh, {});
    f.scene.transform(entity).position = {0, 0, 0};
    const auto pass = f.makePass();
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);

    // The cube's radius is 0.87 m: its errors are 0.017 m and 0.17 m. They cover that times the pixels of a metre over the distance.
    const auto trianglesAt = [&](float distance, float allowedPixels) {
        return f.record(*pass, false, nullptr, nullptr, true, LodView{{0, 0, distance}, ppm, allowedPixels}).triangles;
    };
    CHECK(trianglesAt(2.0f, 1.0f) == 12);       // close: 7.4 and 74 pixels
    CHECK(trianglesAt(20.0f, 1.0f) == 6);       // 0.74 pixels for the first level, 7.4 for the second
    CHECK(trianglesAt(500.0f, 1.0f) == 2);      // both under a pixel
    CHECK(trianglesAt(500.0f, 0.0f) == 12);     // levels of detail off: always the full mesh
    CHECK(trianglesAt(20.0f, 10.0f) == 2);      // allowing ten pixels of error, the coarsest is fine at 20 m
}

TEST_CASE("things of one mesh at different distances are drawn in separate groups by level, and each group in one call")
{
    Fixture f;
    MeshData data = makeCube();
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 18), 0.02f});
    const MeshHandle mesh = f.assets.addMesh(data, "levelled");
    for (const float z : {0.0f, -1.0f, -400.0f, -500.0f}) {
        const EntityId entity = f.scene.createEntity("Thing");
        f.scene.setMesh(entity, mesh, {});
        f.scene.transform(entity).position = {0, 0, z};
    }
    const auto pass = f.makePass();
    const ScenePass::Drawn drawn = f.record(*pass, false, nullptr, nullptr, true, LodView{{0, 0, 5}, pixelsPerMetre(1.0f, 1080.0f), 1.0f});
    CHECK(drawn.drawCalls == 2);                       // the near two in full, the far two coarse
    CHECK(drawn.triangles == 2 * 12 + 2 * 6);
    CHECK(drawn.entitiesDrawn == 4);
}

TEST_CASE("while a thing changes level it is drawn twice, both levels, so that they can cross-fade, and outside the change it is drawn once")
{
    Fixture f;
    MeshData data = makeCube();
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 18), 0.02f}); // 6 triangles
    const MeshHandle mesh = f.assets.addMesh(data, "levelled");
    const EntityId entity = f.scene.createEntity("Thing");
    f.scene.setMesh(entity, mesh, {});
    f.scene.transform(entity).position = {0, 0, 0};
    const auto pass = f.makePass();
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    // The first level's error covers 17.1 / d pixels: it is allowed (one pixel) from 17.1 m, and fades in from 11.4 m.
    const auto drawnAt = [&](float distance) { return f.record(*pass, false, nullptr, nullptr, true, LodView{{0, 0, distance}, ppm, 1.0f}); };

    const ScenePass::Drawn close = drawnAt(8.0f);
    CHECK(close.drawCalls == 1);
    CHECK(close.triangles == 12);
    const ScenePass::Drawn changing = drawnAt(14.0f);
    CHECK(changing.drawCalls == 2);               // the full cube and the coarse one
    CHECK(changing.entitiesDrawn == 2);
    CHECK(changing.triangles == 12 + 6);
    const ScenePass::Drawn far = drawnAt(30.0f);
    CHECK(far.drawCalls == 1);
    CHECK(far.triangles == 6);
}
