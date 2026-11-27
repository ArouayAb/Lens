// Tests of ShadowPass: the shadows of the sun. Which meshes cast, how big the map is, and when it is drawn.
#include <doctest/doctest.h>

#include <cmath>
#include "engine/CameraMath.hpp"
#include "engine/EntitySystem.hpp"
#include "engine/ShadowPass.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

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
    f.pass.prepare(ShadowQuality::Off, f.scene, f.assets, f.sun());
    CHECK(f.pass.shadow() == nullptr);
}

TEST_CASE("a mesh that is drawn casts a shadow, fitted around it")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());

    const DirectionalShadow* shadow = f.pass.shadow();
    REQUIRE(shadow != nullptr);
    CHECK(shadow->texelWorldSize > 0.0f);
    CHECK(shadow->depthBias > 0.0f);
}

TEST_CASE("no shadow without something to cast it, without a sun, or when what is there is see-through")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);

    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
    CHECK(f.pass.shadow() == nullptr); // an empty scene

    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    const EntityId pane = f.addCube({0, 0, 0}, f.assets.addMaterial(glass, "glass"));
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
    CHECK(f.pass.shadow() == nullptr); // glass casts nothing

    f.scene.destroy(pane);
    f.addCube({0, 0, 0});
    const EntityId lamp = f.scene.createEntity("Dark sun");
    f.scene.setLight(lamp, DirectionalLight{{0, -1, 0}, {1, 1, 1}, 0.0f});
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
    CHECK(f.pass.shadow() == nullptr); // a sun that gives no light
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

    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
    CHECK(f.pass.shadow() != nullptr);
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
        f.pass.prepare(ShadowQuality::Low, f.scene, f.assets, f.sun());
        f.record(ShadowQuality::Low);
        CHECK(f.device.stats().renderTexturePasses == static_cast<size_t>(frame));
        CHECK(f.device.stats().draws == static_cast<size_t>(frame)); // two cubes, one mesh: one instanced draw
    }
}

TEST_CASE("with shadows off the one-pixel map is cleared once, so that it can be read, and then left alone")
{
    Fixture f;
    f.pass.prepare(ShadowQuality::Off, f.scene, f.assets, f.sun());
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
    alone.pass.prepare(ShadowQuality::Medium, alone.scene, alone.assets, alone.sun());

    Fixture hung;
    hung.pass.adapt(ShadowQuality::Medium);
    const EntityId rig = hung.scene.createEntity("Rig");
    hung.scene.transform(rig).position = {100, 0, 0};
    const EntityId cube = hung.addCube({0, 0, 0});
    hung.scene.setParent(cube, rig, false);
    hung.pass.prepare(ShadowQuality::Medium, hung.scene, hung.assets, hung.sun());

    REQUIRE(alone.pass.shadow() != nullptr);
    REQUIRE(hung.pass.shadow() != nullptr);
    for (size_t i = 0; i < 16; ++i) {
        CHECK(hung.pass.shadow()->viewProjection.data()[i] == doctest::Approx(alone.pass.shadow()->viewProjection.data()[i]));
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

    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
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
    f.pass.prepare(ShadowQuality::Off, f.scene, f.assets, f.sun());
    const PassCount cleared = f.record(ShadowQuality::Off); // the first time, the one-pixel map is cleared
    CHECK(cleared.drawCalls == 0);
    CHECK(cleared.entitiesSeen == 0);
    CHECK(f.record(ShadowQuality::Off).drawCalls == 0);
}

namespace {

    Frustum lookingAtTheOrigin()
    {
        Camera camera;
        camera.position = {0, 5, 12};
        camera.target = {0, 0, 0};
        camera.fovY = Angle::degrees(60.0f);
        camera.nearPlane = 0.5f;
        camera.farPlane = 60.0f;
        return Frustum(camera.projection(16.0f / 9.0f) * camera.view());
    }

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

TEST_CASE("with a view, a caster whose shadow cannot fall on anything seen is not drawn into the map, and one whose shadow can is")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});            // in the view
    f.addCube({500, 0, 0});          // far to the side: with the sun straight down its shadow falls where it is
    f.addCube({0, 0, 500});          // far behind the camera
    const Frustum view = lookingAtTheOrigin();

    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, sunShining({0, -1, 0}), &view);
    const PassCount culled = f.record(ShadowQuality::Medium);
    CHECK(culled.entitiesSeen == 3);
    CHECK(culled.entitiesDrawn == 1);
    CHECK(culled.drawCalls == 1);

    // A sun low in the sky that shines towards -x: a thing far to the +x of the view throws its shadow into it, so it stays; one far to the -x throws it further away, and goes.
    Fixture g;
    g.pass.adapt(ShadowQuality::Medium);
    g.addCube({0, 0, 0});
    g.addCube({40, 0, 0});           // upwind of the view, its shadow is long: it reaches
    g.addCube({-400, 0, 0});         // downwind: the shadow falls away from the view
    g.pass.prepare(ShadowQuality::Medium, g.scene, g.assets, sunShining({-1, -0.05f, 0}), &view);
    CHECK(g.record(ShadowQuality::Medium).entitiesDrawn == 2);
}

TEST_CASE("the map is fitted around all the casters, culled or not, so what is in it where it is looked at is the same")
{
    Fixture with, without;
    for (Fixture* f : {&with, &without}) {
        f->pass.adapt(ShadowQuality::Medium);
        f->addCube({0, 0, 0});
        f->addCube({300, 0, 0});
        f->addCube({-200, 0, 100});
    }
    const Frustum view = lookingAtTheOrigin();
    const FrameLights sun = sunShining({-0.4f, -1.0f, -0.3f});
    with.pass.prepare(ShadowQuality::Medium, with.scene, with.assets, sun, &view);
    without.pass.prepare(ShadowQuality::Medium, without.scene, without.assets, sun);

    REQUIRE(with.pass.shadow() != nullptr);
    REQUIRE(without.pass.shadow() != nullptr);
    for (size_t column = 0; column < 4; ++column) {
        CHECK(with.pass.shadow()->viewProjection[column].x == without.pass.shadow()->viewProjection[column].x);
        CHECK(with.pass.shadow()->viewProjection[column].y == without.pass.shadow()->viewProjection[column].y);
        CHECK(with.pass.shadow()->viewProjection[column].z == without.pass.shadow()->viewProjection[column].z);
    }
    CHECK(with.pass.shadow()->texelWorldSize == without.pass.shadow()->texelWorldSize);
    CHECK(with.record(ShadowQuality::Medium).entitiesDrawn < without.record(ShadowQuality::Medium).entitiesDrawn); // and still some were left out
}

TEST_CASE("a view that makes no sense leaves nothing out, and no view leaves nothing out")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    f.addCube({0, 0, 0});
    f.addCube({500, 0, 0});
    Mat4 zeros;                               // a matrix of zeros: it cannot be inverted, and the corners of its view are not numbers
    zeros.columns = {Vec4{0, 0, 0, 0}, Vec4{0, 0, 0, 0}, Vec4{0, 0, 0, 0}, Vec4{0, 0, 0, 0}};
    const Frustum broken(zeros);
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun(), &broken);
    CHECK(f.record(ShadowQuality::Medium).entitiesDrawn == 2);

    const Frustum unit{Mat4{}};               // the identity: a view that is the box from -1 to 1 (and 0 to 1 deep). A sensible one, so the far cube is left out
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun(), &unit);
    CHECK(f.record(ShadowQuality::Medium).entitiesDrawn == 1);
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun(), nullptr);
    CHECK(f.record(ShadowQuality::Medium).entitiesDrawn == 2);
}

TEST_CASE("a caster that is left out never shadows a point of the view: random suns, cameras and casters, with the rays from the view to the sun")
{
    // The property that matters. Whatever the sun, the camera and the caster, if the caster is dropped, no ray from a point inside the view towards the sun hits it. (A caster that is kept for
    // nothing is only a waste, and is not tested; most casters far from the view must be dropped, which is checked at the end.)
    uint32_t state = 31u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    Fixture f;
    f.pass.adapt(ShadowQuality::Medium);
    const EntityId caster = f.addCube({0, 0, 0});
    int dropped = 0, kept = 0, wronglyDropped = 0;
    for (int trial = 0; trial < 1500; ++trial) {
        Camera camera;
        camera.position = {random(-30, 30), random(0, 30), random(-30, 30)};
        camera.target = camera.position + normalize(Vec3{random(-1, 1), random(-0.6f, 0.2f), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f});
        camera.fovY = Angle::degrees(random(30, 100));
        camera.nearPlane = random(0.2f, 1.0f);
        camera.farPlane = random(20.0f, 120.0f);
        const float aspect = random(0.7f, 2.0f);
        const Mat4 worldToClip = camera.projection(aspect) * camera.view();
        const Frustum view(worldToClip);
        const Vec3 light = normalize(Vec3{random(-1, 1), random(-1, -0.05f), random(-1, 1)}); // the way it travels: always down a little

        const Vec3 where{random(-150, 150), random(-5, 30), random(-150, 150)};
        const Vec3 scale{random(0.5f, 8), random(0.5f, 8), random(0.5f, 8)};
        f.scene.transform(caster).position = where;
        f.scene.transform(caster).scale = scale;
        f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, sunShining(light), &view);
        const bool isKept = f.record(ShadowQuality::Medium).drawCalls == 1;
        if (isKept) {
            ++kept;
            continue;
        }
        ++dropped;
        const Bounds box = transformBounds({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, f.scene.worldMatrixOf(entt::entity{caster.id}));
        for (int sample = 0; sample < 80; ++sample) {
            // A point inside the view: a place in clip space (inside its cube) taken back to the world.
            const Vec4 world = worldToClip.inverse() * Vec4{random(-1, 1), random(-1, 1), random(0, 1), 1.0f};
            const Vec3 point = world.xyz() / world.w;
            if (rayHits(point, light * -1.0f, box)) {
                ++wronglyDropped;
                break;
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

    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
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
    f.pass.prepare(ShadowQuality::Medium, f.scene, f.assets, f.sun());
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
