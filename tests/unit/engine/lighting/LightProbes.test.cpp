// Tests of LightProbes: what has been baked for the volumes of a scene, and which volume is in use.
#include <doctest/doctest.h>

#include "fixtures/NullWorld.hpp"
#include "engine/lighting/LightProbes.hpp"
#include "engine/lighting/ProbeMath.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    struct Fixture {
        World world;
        LightProbes probes{world.device};

        EntityId addVolume(const Vec3& at, const LightProbeVolume& volume = {}, const char* name = "Volume")
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = at;
            world.scene.setLightProbeVolume(entity, volume);
            return entity;
        }

        // Bakes a volume with probes that all see `light`.
        void bake(EntityId entity, const Vec3& light = {1, 1, 1})
        {
            const LightProbeVolume volume = world.scene.lightProbeVolume(entity);
            AmbientCube cube;
            for (Vec3& face : cube.faces) face = light;
            probes.set(entity, volume, world.scene.worldTransform(entity).position, probeImage(volume, std::vector<AmbientCube>(static_cast<size_t>(probeCount(volume)), cube)));
        }
    };

} // namespace

TEST_CASE("nothing is baked at first, and a baked volume is the one in use while the scene still has it as it was")
{
    Fixture f;
    const EntityId room = f.addVolume({1, 2, 3});
    CHECK(f.probes.active(f.world.scene) == nullptr);
    CHECK(f.probes.volumeCount() == 0);
    f.bake(room);
    REQUIRE(f.probes.active(f.world.scene) != nullptr);
    CHECK(f.probes.volumeCount() == 1);
    CHECK(f.probes.has(room));
    CHECK(f.probes.activeEntity(f.world.scene) == room);
    CHECK(f.probes.active(f.world.scene)->volume == f.world.scene.lightProbeVolume(room));
    CHECK(f.probes.bytes() > 0);
}

TEST_CASE("a volume that moved, or changed its size or its probes, is out of date and not used, but its intensity can change without a new bake")
{
    Fixture f;
    const EntityId room = f.addVolume({0, 0, 0});
    f.bake(room);
    LightProbeVolume volume = f.world.scene.lightProbeVolume(room);
    volume.intensity = 0.5f;
    f.world.scene.setLightProbeVolume(room, volume);
    CHECK(f.probes.active(f.world.scene) != nullptr);
    CHECK(LightProbes::intensityOf(f.world.scene, room) == 0.5f);

    volume.size.x += 1.0f;
    f.world.scene.setLightProbeVolume(room, volume);
    CHECK(f.probes.active(f.world.scene) == nullptr);
    volume.size.x -= 1.0f;
    f.world.scene.setLightProbeVolume(room, volume);
    CHECK(f.probes.active(f.world.scene) != nullptr);
    volume.countX += 1;
    f.world.scene.setLightProbeVolume(room, volume);
    CHECK(f.probes.active(f.world.scene) == nullptr);
    volume.countX -= 1;
    f.world.scene.setLightProbeVolume(room, volume);

    f.world.scene.transform(room).position = {0.5f, 0, 0};
    CHECK(f.probes.active(f.world.scene) == nullptr);
    f.world.scene.transform(room).position = {0, 0, 0};
    CHECK(f.probes.active(f.world.scene) != nullptr);

    f.world.scene.remove<LightProbeVolume>(room);
    CHECK(f.probes.active(f.world.scene) == nullptr);
    CHECK(LightProbes::intensityOf(f.world.scene, room) == 0.0f);
    f.world.scene.destroy(room);
    CHECK(LightProbes::intensityOf(f.world.scene, room) == 0.0f);
}

TEST_CASE("with several volumes the first by entity that is in order is used, and baking one again replaces it")
{
    Fixture f;
    const EntityId first = f.addVolume({0, 0, 0}, {}, "First");
    const EntityId second = f.addVolume({50, 0, 0}, {}, "Second");
    f.bake(second);
    CHECK(f.probes.activeEntity(f.world.scene) == second);
    f.bake(first);
    CHECK(f.probes.activeEntity(f.world.scene) == first);
    CHECK(f.probes.volumeCount() == 2);
    const uint64_t bytes = f.probes.bytes();
    f.bake(first, {2, 2, 2});
    CHECK(f.probes.volumeCount() == 2); // replaced, not added
    CHECK(f.probes.bytes() == bytes);
    f.world.scene.destroy(first);
    CHECK(f.probes.activeEntity(f.world.scene) == second); // the first is gone: the next one is used
}

TEST_CASE("clearing forgets everything")
{
    Fixture f;
    const EntityId room = f.addVolume({0, 0, 0});
    f.bake(room);
    f.probes.clear();
    CHECK(f.probes.active(f.world.scene) == nullptr);
    CHECK(f.probes.volumeCount() == 0);
    CHECK(f.probes.bytes() == 0);
    f.probes.clear(); // again: nothing to do
    CHECK(f.probes.activeEntity(f.world.scene) == EntityId{});
}
