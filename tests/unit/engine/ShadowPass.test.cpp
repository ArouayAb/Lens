// Tests of ShadowPass: the shadows of the sun. Which meshes cast, how big the map is, and when it is drawn.
#include <doctest/doctest.h>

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
        ShadowPass pass{device};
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
            const PassCount drawn = pass.record(*commandList, quality);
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

TEST_CASE("with shadows on the map is drawn every frame, one draw for each caster")
{
    Fixture f;
    f.pass.adapt(ShadowQuality::Low);
    f.addCube({0, 0, 0});
    f.addCube({3, 0, 0});

    for (int frame = 1; frame <= 2; ++frame) {
        f.pass.prepare(ShadowQuality::Low, f.scene, f.assets, f.sun());
        f.record(ShadowQuality::Low);
        CHECK(f.device.stats().renderTexturePasses == static_cast<size_t>(frame));
        CHECK(f.device.stats().draws == static_cast<size_t>(2 * frame));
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
    CHECK(drawn.drawCalls == 2);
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
