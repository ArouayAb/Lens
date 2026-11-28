// Tests of ShadowPass: the shadows of the sun, in cascades. Which meshes cast, into which cascade, how big the map is, and when it is drawn.
#include <doctest/doctest.h>

#include <cmath>
#include "engine/frame/CameraMath.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/passes/ShadowPass.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // The camera of most tests: five metres up and twelve back, looking at the origin, 60 degrees, a wide picture, 0.1 to 100.
    ShadowView viewOf(uint32_t cascades = 1, bool cull = false, float distance = 100.0f)
    {
        Camera camera;
        camera.position = {0, 5, 12};
        camera.target = {0, 0, 0};
        ShadowView view;
        view.camera = {camera.view(), std::tan(Angle::degrees(60.0f).radians() * 0.5f), 16.0f / 9.0f, 0.1f, 100.0f};
        view.cascades = cascades;
        view.cull = cull;
        view.distance = distance;
        return view;
    }

    // A device, assets and a scene, and a command list to record into.
    struct Fixture {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        ShadowPass pass{device, 2};
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({64, 64});

        EntityId addCube(const Vec3& position, MaterialHandle material = {})
        {
            const EntityId entity = scene.createEntity("Cube");
            scene.transform(entity).position = position;
            scene.setMesh(entity, assets.cube(), material);
            return entity;
        }
        FrameLights sun() const { return gatherLights(scene, {0, 0, 0}); } // the default sun when the scene has none

        // Prepares the pass: with the default camera, one cascade and nothing left out unless the test says so.
        void prepare(ShadowQuality quality, const ShadowView& view, const FrameLights& lights) { pass.prepare(quality, view, scene, assets, lights); }
        void prepare(ShadowQuality quality) { prepare(quality, viewOf(), sun()); }

        // Records the pass in one frame.
        PassCount record(ShadowQuality quality)
        {
            Rhi::CommandList* commandList = target->beginFrame();
            REQUIRE(commandList != nullptr);
            const PassCount drawn = pass.record(*commandList, quality, 0);
            target->endFrame();
            return drawn;
        }
    };

} // namespace

TEST_CASE("the shadow map is one pixel without shadows, and the size of the quality with them")
{
    Fixture f;
    CHECK(f.pass.map().extent() == Rhi::Extent{1, 1});

    CHECK(f.pass.adapt(ShadowQuality::Medium));
    CHECK(f.pass.map().extent() == Rhi::Extent{2048, 2048});
    CHECK_FALSE(f.pass.adapt(ShadowQuality::Medium)); // nothing to make again

    CHECK(f.pass.adapt(ShadowQuality::Low));
    CHECK(f.pass.map().extent().width == 1024);
    CHECK(f.pass.adapt(ShadowQuality::High));
    CHECK(f.pass.map().extent().width == 4096);
    CHECK(f.pass.adapt(ShadowQuality::Off));
    CHECK(f.pass.map().extent() == Rhi::Extent{1, 1});
}

TEST_CASE("the quality of a shadow map gives its size")
{
    CHECK(shadowMapResolution(ShadowQuality::Off) == 1);
    CHECK(shadowMapResolution(ShadowQuality::Low) == 1024);
    CHECK(shadowMapResolution(ShadowQuality::Medium) == 2048);
    CHECK(shadowMapResolution(ShadowQuality::High) == 4096);
}

TEST_CASE("with shadows off there is no shadow, even with a sun and things to cast it")
{
    Fixture f;
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Off);
    CHECK(f.pass.shadows() == nullptr);
}

TEST_CASE("a mesh that is drawn casts a shadow, fitted around the camera's view")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Medium);

    const ShadowSet* shadows = f.pass.shadows();
    REQUIRE(shadows != nullptr);
    REQUIRE(shadows->count == 1);
    CHECK(shadows->cascades[0].texelWorldSize > 0.0f);
    CHECK(shadows->cascades[0].depthBias > 0.0f);
}

TEST_CASE("no shadow without something to cast it, without a sun, or when what is there is see-through")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);

    f.prepare(ShadowQuality::Medium);
    CHECK(f.pass.shadows() == nullptr); // an empty scene

    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    const EntityId pane = f.addCube({0, 0, 0}, f.assets.addMaterial(glass, "glass"));
    f.prepare(ShadowQuality::Medium);
    CHECK(f.pass.shadows() == nullptr); // glass casts nothing

    f.scene.destroy(pane);
    f.addCube({0, 0, 0});
    const EntityId lamp = f.scene.createEntity("Dark sun");
    f.scene.setLight(lamp, DirectionalLight{{0, -1, 0}, {1, 1, 1}, 0.0f});
    f.prepare(ShadowQuality::Medium);
    CHECK(f.pass.shadows() == nullptr); // a sun that gives no light

    f.scene.setLight(lamp, DirectionalLight{{0, -1, 0}, {1, 1, 1}, 1.0f});
    ShadowView nowhere = viewOf();
    nowhere.distance = 0.05f; // shadows that reach less far than the camera's near plane: there is no range to cast into
    f.prepare(ShadowQuality::Medium, nowhere, f.sun());
    CHECK(f.pass.shadows() == nullptr);
}

TEST_CASE("a mesh that was released casts nothing and does not stop the others")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle shape = f.assets.addMesh(triangle);
    f.scene.setMesh(f.scene.createEntity("Gone"), shape);
    f.addCube({0, 0, 0});
    f.assets.dropMesh(shape);

    f.prepare(ShadowQuality::Medium);
    CHECK(f.pass.shadows() != nullptr);
    f.record(ShadowQuality::Medium);
    CHECK(f.device.stats().draws == 1); // only the cube
}

TEST_CASE("with shadows on the map is drawn every frame, one draw for each mesh that casts, however many casters share it")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Low);
    f.addCube({0, 0, 0});
    f.addCube({3, 0, 0});

    for (int frame = 1; frame <= 2; ++frame) {
        f.prepare(ShadowQuality::Low);
        f.record(ShadowQuality::Low);
        CHECK(f.device.stats().renderTexturePasses == static_cast<size_t>(frame));
        CHECK(f.device.stats().draws == static_cast<size_t>(frame)); // two cubes, one mesh: one instanced draw
    }
}

TEST_CASE("with shadows off the one-pixel map is cleared once, so that it can be read, and then left alone")
{
    Fixture f;
    f.prepare(ShadowQuality::Off);
    f.record(ShadowQuality::Off);
    CHECK(f.device.stats().renderTexturePasses == 1);

    f.record(ShadowQuality::Off);
    f.record(ShadowQuality::Off);
    CHECK(f.device.stats().renderTexturePasses == 1);
    CHECK(f.device.stats().draws == 0);
}

TEST_CASE("a map made again is cleared again, so that it can be read")
{
    Fixture f;
    f.record(ShadowQuality::Off);
    CHECK(f.device.stats().renderTexturePasses == 1);

    f.pass.adapt(ShadowQuality::Low);
    f.pass.adapt(ShadowQuality::Off); // back to a new one-pixel map
    f.record(ShadowQuality::Off);
    CHECK(f.device.stats().renderTexturePasses == 2);
}

TEST_CASE("a mesh under a parent casts its shadow from where it is in the world")
{
    Fixture alone;
    alone.pass.adapt(ShadowQuality::Medium);
    alone.addCube({100, 0, 0});
    alone.prepare(ShadowQuality::Medium);

    Fixture hung;
    hung.pass.adapt(ShadowQuality::Medium);
    const EntityId rig = hung.scene.createEntity("Rig");
    hung.scene.transform(rig).position = {100, 0, 0};
    const EntityId cube = hung.addCube({0, 0, 0});
    hung.scene.setParent(cube, rig, false);
    hung.prepare(ShadowQuality::Medium);

    REQUIRE(alone.pass.shadows() != nullptr);
    REQUIRE(hung.pass.shadows() != nullptr);
    for (size_t i = 0; i < 16; ++i) {
        CHECK(hung.pass.shadows()->cascades[0].viewProjection.data()[i] == doctest::Approx(alone.pass.shadows()->cascades[0].viewProjection.data()[i]));
    }
}

TEST_CASE("the pass says what it drew: the casters it drew, their triangles, and the entities it looked at, glass included")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.addCube({3, 0, 0});
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    f.addCube({6, 0, 0}, f.assets.addMaterial(glass, "glass")); // looked at, but it casts nothing
    f.scene.createEntity("No mesh at all");                    // not looked at: nothing to draw

    f.prepare(ShadowQuality::Medium);
    const PassCount drawn = f.record(ShadowQuality::Medium);
    CHECK(drawn.drawCalls == 1); // the two cubes share a mesh: one instanced draw
    CHECK(drawn.triangles == 2u * 12u);
    CHECK(drawn.entitiesDrawn == 2);
    CHECK(drawn.entitiesSeen == 3);
}

TEST_CASE("a pass that only cleared the map, or did nothing, has drawn nothing")
{
    Fixture f;
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Off);
    const PassCount cleared = f.record(ShadowQuality::Off); // the first time, the one-pixel map is cleared
    CHECK(cleared.drawCalls == 0);
    CHECK(cleared.entitiesSeen == 0);
    CHECK(f.record(ShadowQuality::Off).drawCalls == 0);
}

namespace {

    // The light as a FrameLights: the way it travels, and bright.
    FrameLights sunShining(const Vec3& direction)
    {
        FrameLights lights;
        const Vec3 unit = normalize(direction);
        lights.lightDirection = Vec4{unit, 0.0f};
        lights.lightColor = Vec4{1.0f, 1.0f, 1.0f, 0.0f};
        return lights;
    }

    // Whether a ray from `from` along `direction` hits the box (the slab test).
    bool rayHits(const Vec3& from, const Vec3& direction, const Bounds& box)
    {
        float near = 0.0f, far = std::numeric_limits<float>::max();
        for (int axis = 0; axis < 3; ++axis) {
            const float origin = axis == 0 ? from.x : axis == 1 ? from.y : from.z;
            const float step = axis == 0 ? direction.x : axis == 1 ? direction.y : direction.z;
            const float low = axis == 0 ? box.min.x : axis == 1 ? box.min.y : box.min.z;
            const float high = axis == 0 ? box.max.x : axis == 1 ? box.max.y : box.max.z;
            if (std::fabs(step) < 1e-9f) {
                if (origin < low || origin > high) return false;
                continue;
            }
            float t0 = (low - origin) / step, t1 = (high - origin) / step;
            if (t0 > t1) std::swap(t0, t1);
            near = std::max(near, t0);
            far = std::min(far, t1);
            if (near > far) return false;
        }
        return true;
    }

} // namespace

TEST_CASE("the view is cut into the cascades asked for, from the near plane to the end of the shadows, each with a tile of the map")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Medium, viewOf(3, false, 60.0f), f.sun());
    const ShadowSet* shadows = f.pass.shadows();
    REQUIRE(shadows != nullptr);
    REQUIRE(shadows->count == 3);
    CHECK(shadows->distance == doctest::Approx(60.0f));
    CHECK(shadows->cascades[0].splitFar > 0.1f);
    CHECK(shadows->cascades[1].splitFar > shadows->cascades[0].splitFar);
    CHECK(shadows->cascades[2].splitFar == doctest::Approx(60.0f));
    for (uint32_t i = 0; i < 3; ++i) {
        CHECK(shadows->cascades[i].blendStart < shadows->cascades[i].splitFar);
        CHECK(shadows->cascades[i].uvScale == 0.5f); // a quarter of the map each
    }
    CHECK(shadows->cascades[0].blendStart > 0.1f);
    for (uint32_t i = 0; i < 3; ++i) CHECK(shadows->cascades[i].uvTexel == doctest::Approx(1.0f / 2048.0f)); // a pixel of the map, whatever the size of the tile: the shader's filter steps by it
    CHECK(shadows->cascades[1].blendStart > shadows->cascades[0].blendStart);
    // Where each tile is: the top left, the top right, the bottom left.
    CHECK(shadows->cascades[0].uvOffsetX == 0.0f);
    CHECK(shadows->cascades[0].uvOffsetY == 0.0f);
    CHECK(shadows->cascades[1].uvOffsetX == 0.5f);
    CHECK(shadows->cascades[1].uvOffsetY == 0.0f);
    CHECK(shadows->cascades[2].uvOffsetX == 0.0f);
    CHECK(shadows->cascades[2].uvOffsetY == 0.5f);
    // Each tile is 1024 pixels of the 2048 map: the first slice is small, so its pixels are small too.
    CHECK(shadows->cascades[0].texelWorldSize < shadows->cascades[1].texelWorldSize);
    CHECK(shadows->cascades[1].texelWorldSize < shadows->cascades[2].texelWorldSize);

    // One cascade has the whole map; four have the four tiles; more than four, or none, are four and one.
    f.prepare(ShadowQuality::Medium, viewOf(1), f.sun());
    CHECK(f.pass.shadows()->count == 1);
    CHECK(f.pass.shadows()->cascades[0].uvScale == 1.0f);
    f.prepare(ShadowQuality::Medium, viewOf(4), f.sun());
    CHECK(f.pass.shadows()->count == 4);
    CHECK(f.pass.shadows()->cascades[3].uvOffsetX == 0.5f);
    CHECK(f.pass.shadows()->cascades[3].uvOffsetY == 0.5f);
    f.prepare(ShadowQuality::Medium, viewOf(9), f.sun());
    CHECK(f.pass.shadows()->count == 4);
    f.prepare(ShadowQuality::Medium, viewOf(0), f.sun());
    CHECK(f.pass.shadows()->count == 1);
}

TEST_CASE("the nearest cascade has far smaller pixels than a single cascade over the same range: that is what the cascades are for")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Medium, viewOf(1), f.sun());
    const float single = f.pass.shadows()->cascades[0].texelWorldSize;
    f.prepare(ShadowQuality::Medium, viewOf(3), f.sun());
    const float nearest = f.pass.shadows()->cascades[0].texelWorldSize;
    CHECK(nearest < single * 0.25f); // the slice is much smaller, and a tile is half the map across: still far finer
}

TEST_CASE("the shadows end at the distance asked for, or at the camera's far plane when that is nearer")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Medium, viewOf(2, false, 5000.0f), f.sun());
    CHECK(f.pass.shadows()->distance == doctest::Approx(100.0f)); // the far plane of the test camera
    f.prepare(ShadowQuality::Medium, viewOf(2, false, 30.0f), f.sun());
    CHECK(f.pass.shadows()->distance == doctest::Approx(30.0f));
}

TEST_CASE("each cascade is drawn into its own tile: a draw for each mesh in each, after a viewport on the tile")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.addCube({3, 0, 0});
    f.prepare(ShadowQuality::Medium, viewOf(3, false), f.sun()); // nothing left out: both cubes in every cascade
    const PassCount drawn = f.record(ShadowQuality::Medium);
    CHECK(drawn.drawCalls == 3);           // one mesh, three cascades
    CHECK(drawn.entitiesDrawn == 6);       // each cube in each cascade
    CHECK(drawn.triangles == 6u * 12u);
    CHECK(f.device.stats().viewports == 3);
    CHECK(f.pass.castersIn(0) == 2);
    CHECK(f.pass.castersIn(2) == 2);
    CHECK(f.pass.castersIn(3) == 0);       // there is no fourth

    // One cascade needs no viewport: it has the whole map.
    Fixture g;
    g.pass.adapt(ShadowQuality::Medium);
    g.addCube({0, 0, 0});
    g.prepare(ShadowQuality::Medium, viewOf(1), g.sun());
    static_cast<void>(g.record(ShadowQuality::Medium));
    CHECK(g.device.stats().viewports == 0);
}

TEST_CASE("a caster that cannot shadow a cascade's slice is not drawn into it, and one that can is")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});            // in the view
    f.addCube({500, 0, 0});          // far to the side: with the sun straight down its shadow falls where it is
    f.addCube({0, 0, 500});          // far behind the camera
    f.prepare(ShadowQuality::Medium, viewOf(2, true), sunShining({0, -1, 0}));
    const PassCount culled = f.record(ShadowQuality::Medium);
    CHECK(culled.entitiesSeen == 3);
    CHECK(f.pass.castersIn(0) + f.pass.castersIn(1) >= 1);
    CHECK(f.pass.castersIn(0) <= 1);
    CHECK(f.pass.castersIn(1) <= 1); // never the far ones
    CHECK(culled.entitiesDrawn <= 2);

    // The same without the culling: everything in every cascade.
    f.prepare(ShadowQuality::Medium, viewOf(2, false), sunShining({0, -1, 0}));
    CHECK(f.pass.castersIn(0) == 3);
    CHECK(f.pass.castersIn(1) == 3);

    // A sun low in the sky that shines towards -x: a thing far to the +x of the view throws its shadow into it, so it stays; one far to the -x throws it further away, and goes.
    Fixture g;
    g.pass.adapt(ShadowQuality::Medium);
    g.addCube({0, 0, 0});
    g.addCube({40, 0, 0});           // upwind of the view, its shadow is long: it reaches
    g.addCube({-10000, 0, 0});       // downwind: the shadow falls away from the view
    g.prepare(ShadowQuality::Medium, viewOf(1, true), sunShining({-1, -0.05f, 0}));
    CHECK(g.pass.castersIn(0) == 2);
}

TEST_CASE("a cascade is as deep as it needs to hold the casters between its slice and the sun")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.prepare(ShadowQuality::Medium, viewOf(1, true), sunShining({0, -1, 0}));
    const float bias = f.pass.shadows()->cascades[0].depthBias;

    const EntityId tower = f.addCube({0, 200, 0}); // far above the view, toward the sun
    f.scene.transform(tower).scale = {2, 2, 2};
    f.prepare(ShadowQuality::Medium, viewOf(1, true), sunShining({0, -1, 0}));
    CHECK(f.pass.castersIn(0) == 2);                              // it is above the view, and shadows it
    CHECK(f.pass.shadows()->cascades[0].depthBias < bias * 0.8f); // so the depth range is deeper
}

TEST_CASE("a caster that is left out of a cascade never shadows a point of its slice: random suns, cameras and casters, with the rays from the slice to the sun")
{
    // The property that matters. Whatever the sun, the camera and the caster, if the caster is dropped from a cascade, no ray from a point inside that cascade's slice towards the sun hits it. (A
    // caster that is kept for nothing is only a waste, and is not tested; most casters far from the view must be dropped, which is checked at the end.)
    uint32_t state = 31u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    const EntityId caster = f.addCube({0, 0, 0});
    int dropped = 0, kept = 0, wronglyDropped = 0;
    for (int trial = 0; trial < 600; ++trial) {
        Camera camera;
        camera.position = {random(-30, 30), random(0, 30), random(-30, 30)};
        camera.target = camera.position + normalize(Vec3{random(-1, 1), random(-0.6f, 0.2f), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f});
        camera.fovY = Angle::degrees(random(30, 100));
        camera.nearPlane = random(0.2f, 1.0f);
        camera.farPlane = random(20.0f, 120.0f);
        const float aspect = random(0.7f, 2.0f);
        const float tanHalf = std::tan(camera.fovY.radians() * 0.5f);
        ShadowView view;
        view.camera = {camera.view(), tanHalf, aspect, camera.nearPlane, camera.farPlane};
        view.cascades = 1 + static_cast<uint32_t>(random(0, 3.99f));
        view.distance = camera.farPlane;
        view.cull = true;
        const Vec3 light = normalize(Vec3{random(-1, 1), random(-1, -0.05f), random(-1, 1)}); // the way it travels: always down a little

        const Vec3 where{random(-150, 150), random(-5, 30), random(-150, 150)};
        f.scene.transform(caster).position = where;
        f.scene.transform(caster).scale = {random(0.5f, 8), random(0.5f, 8), random(0.5f, 8)};
        f.prepare(ShadowQuality::Medium, view, sunShining(light));
        const ShadowSet* shadows = f.pass.shadows();
        REQUIRE(shadows != nullptr);
        const Bounds box = transformBounds({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, f.scene.worldMatrixOf(entt::entity{caster.id}));

        const Vec3 forward = normalize(camera.target - camera.position);
        const Vec3 right = normalize(cross(forward, camera.up));
        const Vec3 up = cross(right, forward);
        for (uint32_t cascade = 0; cascade < shadows->count; ++cascade) {
            if (f.pass.castersIn(cascade) == 1) {
                ++kept;
                continue;
            }
            ++dropped;
            const float sliceNear = cascade == 0 ? camera.nearPlane : shadows->cascades[cascade - 1].blendStart;
            const float sliceFar = shadows->cascades[cascade].splitFar;
            for (int sample = 0; sample < 60; ++sample) {
                // A point inside the slice: a distance in front of the camera, and a place across the view at that distance.
                const float depth = random(sliceNear, sliceFar);
                const Vec3 point = camera.position + forward * depth + right * (random(-1, 1) * depth * tanHalf * aspect) + up * (random(-1, 1) * depth * tanHalf);
                if (rayHits(point, light * -1.0f, box)) {
                    ++wronglyDropped;
                    break;
                }
            }
        }
    }
    CHECK(wronglyDropped == 0);
    CHECK(dropped > 300); // most casters are far from the view, and are dropped,
    CHECK(kept > 100);    // and some are near enough to stay
}

TEST_CASE("casters of different meshes have a draw each, and the same mesh is drawn once with all its casters")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle other = f.assets.addMesh(triangle);
    for (int i = 0; i < 4; ++i) f.addCube({static_cast<float>(i) * 3.0f, 0, 0});
    for (int i = 0; i < 2; ++i) f.scene.setMesh(f.scene.createEntity("Triangle"), other);

    f.prepare(ShadowQuality::Medium);
    const PassCount drawn = f.record(ShadowQuality::Medium);
    CHECK(drawn.drawCalls == 2);
    CHECK(drawn.entitiesDrawn == 6);
    CHECK(drawn.triangles == 4u * 12u + 2u * 1u);
}

TEST_CASE("with instancing off every caster is drawn on its own, and the same things are counted")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    for (int i = 0; i < 5; ++i) f.addCube({static_cast<float>(i) * 3.0f, 0, 0});
    f.prepare(ShadowQuality::Medium);
    Rhi::CommandList* commandList = f.target->beginFrame();
    REQUIRE(commandList != nullptr);
    const PassCount off = f.pass.record(*commandList, ShadowQuality::Medium, 0, false);
    f.target->endFrame();
    const PassCount on = f.record(ShadowQuality::Medium);
    CHECK(off.drawCalls == 5);
    CHECK(on.drawCalls == 1);
    CHECK(off.entitiesDrawn == on.entitiesDrawn);
    CHECK(off.triangles == on.triangles);
}

TEST_CASE("a caster with coarser levels is drawn into the shadow map with the level its distance and the view's error allow")
{
    Fixture f;
    MeshData data = makeCube();
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 18), 0.02f});  // 6 triangles
    data.lods.push_back({std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 6), 0.2f});    // 2 triangles
    const MeshHandle mesh = f.assets.addMesh(data, "levelled");
    const EntityId entity = f.scene.createEntity("Thing");
    f.scene.setMesh(entity, mesh, {});
    f.scene.transform(entity).position = {0, 0, 0};

    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    const auto triangles = [&](float distance, float allowedPixels) {
        ShadowView view = viewOf();
        view.lod = {{0, 0, distance}, ppm, allowedPixels};
        f.prepare(ShadowQuality::Medium, view, f.sun());
        return f.record(ShadowQuality::Medium).triangles;
    };
    // The cube's radius is 0.87 m: the errors are 0.017 and 0.17 m, which at d metres cover those times 860 / d pixels.
    CHECK(triangles(2.0f, 1.0f) == 12);
    CHECK(triangles(20.0f, 1.0f) == 6);
    CHECK(triangles(20.0f, 10.0f) == 2);  // a view that allows more error (the renderer gives shadows twice the picture's) takes the coarsest one here
    CHECK(triangles(20.0f, 0.0f) == 12);  // levels off
}
