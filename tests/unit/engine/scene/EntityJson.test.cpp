// Tests of EntityJson: an entity written as the entry of a scene file, read back by the loader to the same entity, and changed by a merge patch through the loader's own readers.
#include <doctest/doctest.h>

#include <cmath>
#include "fixtures/NullWorld.hpp"
#include "engine/scene/EntityJson.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
using Json = nlohmann::json;

namespace {

    // An entry with every part that can be written without a sound (a sound needs a file).
    Json everything()
    {
        return Json::parse(R"({
            "name": "Everything", "mesh": "cube", "material": "white",
            "transform": {"position": [1, 2, 3], "rotation": [10, 20, 30], "scale": [1, 2, 0.5]},
            "camera": {"fov": 60, "near": 0.2, "far": 80, "active": false},
            "light": {"direction": [0, -1, 0], "color": [1, 0.5, 0.25], "intensity": 1.5},
            "pointLight": {"color": [0.1, 0.2, 0.3], "intensity": 7, "radius": 4.5},
            "spotLight": {"color": [1, 1, 1], "intensity": 9, "radius": 12, "innerAngle": 10, "outerAngle": 30},
            "lightProbeVolume": {"size": [8, 4, 8], "count": [3, 3, 3], "intensity": 0.5},
            "collider": {"shape": "capsule", "size": [0.3, 1, 0.3], "offset": [0, 0.5, 0], "trigger": true, "layer": 2, "mask": 5},
            "rigidBody": {"type": "kinematic", "mass": 3, "friction": 0.25, "restitution": 0.5, "linearDamping": 0.1, "angularDamping": 0.2, "gravityScale": -1, "lockRotation": true, "continuous": true},
            "particleEmitter": {"emitting": false, "rate": 12, "duration": 2, "maxParticles": 500, "lifetime": [0.5, 2], "speed": 3, "spread": 45, "acceleration": [0, -9.81, 0], "drag": 0.5,
                                "size": [0.3, 0.1], "colorStart": [1, 0.5, 0.2, 0.8], "colorEnd": [0, 0, 0, 0], "blend": "alpha", "seed": 7}
        })");
    }

    float quatDot(const Quat& a, const Quat& b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }

} // namespace

TEST_CASE("an entity with every part is written as an entry that the loader reads back to the same entity, and written again the same")
{
    World first;
    const EntityId entity = spawnEntity(everything(), first.scene, first.assets, first.registry);
    const EntityEntry written = entityToJson(first.scene, first.assets, entity);
    CHECK(written.unnamed.empty());

    World second;
    const EntityId again = spawnEntity(written.json, second.scene, second.assets, second.registry);
    const EntityEntry rewritten = entityToJson(second.scene, second.assets, again);
    CHECK(rewritten.json == written.json);

    // The values themselves, and not only their text, are the same.
    CHECK(second.scene.component<PointLight>(again)->radius == doctest::Approx(4.5f));
    CHECK(*second.scene.component<Collider>(again) == *first.scene.component<Collider>(entity));
    CHECK(*second.scene.component<RigidBody>(again) == *first.scene.component<RigidBody>(entity));
    CHECK(*second.scene.component<ParticleEmitter>(again) == *first.scene.component<ParticleEmitter>(entity));
    CHECK(*second.scene.component<SpotLight>(again) == *first.scene.component<SpotLight>(entity));
}

TEST_CASE("a floating point number is written as the shortest text that reads back as the same number")
{
    World world;
    const EntityId entity = spawnEntity(Json::parse(R"({"name":"a","pointLight":{"intensity":0.1,"radius":3.3}})"), world.scene, world.assets, world.registry);
    const Json written = entityToJson(world.scene, world.assets, entity).json;
    CHECK(written["pointLight"]["intensity"].dump() == "0.1");
    CHECK(written["pointLight"]["radius"].dump() == "3.3");
}

TEST_CASE("a rotation survives being written as angles and read back, for many orientations")
{
    World world;
    uint32_t state = 12345;
    const auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
    };
    for (int i = 0; i < 200; ++i) {
        const Quat rotation = Quat::fromEuler(Angle::degrees(next() * 360.0f - 180.0f), Angle::degrees(next() * 170.0f - 85.0f), Angle::degrees(next() * 360.0f - 180.0f));
        const EntityId entity = world.scene.createEntity("r");
        world.scene.transform(entity).rotation = rotation;
        const Json entry = entityToJson(world.scene, world.assets, entity).json;
        const EntityId copy = spawnEntity(entry, world.scene, world.assets, world.registry);
        INFO("rotation " << i);
        CHECK(std::fabs(quatDot(rotation, world.scene.transform(copy).rotation)) > 0.99999f); // the same turn (a quaternion and its negative are one turn)
    }
}

TEST_CASE("the parent is written as its name and read back as the parent, and a parent that does not exist is refused")
{
    World world;
    const EntityId parent = spawnEntity(Json::parse(R"({"name":"Parent"})"), world.scene, world.assets, world.registry);
    const EntityId child = spawnEntity(Json::parse(R"({"name":"Child","parent":"Parent","transform":{"position":[0,1,0]}})"), world.scene, world.assets, world.registry);
    CHECK(world.scene.parent(child) == parent);
    CHECK(entityToJson(world.scene, world.assets, child).json["parent"] == "Parent");
    CHECK_THROWS_AS((void)spawnEntity(Json::parse(R"({"name":"Orphan","parent":"Nobody"})"), world.scene, world.assets, world.registry), std::runtime_error);
}

TEST_CASE("what a file cannot name is told in `unnamed` and left out of the entry")
{
    World world;
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const EntityId entity = world.scene.createEntity("Anonymous");
    world.scene.setMesh(entity, world.assets.addMesh(triangle)); // no name
    const EntityEntry entry = entityToJson(world.scene, world.assets, entity);
    CHECK_FALSE(entry.json.contains("mesh"));
    CHECK(entry.unnamed == std::vector<std::string>{"mesh"});
}

TEST_CASE("a patch moves an entity and keeps what it did not mention")
{
    World world;
    const EntityId entity = spawnEntity(everything(), world.scene, world.assets, world.registry);
    const Quat before = world.scene.transform(entity).rotation;
    patchEntity(Json::parse(R"({"transform":{"position":[9,8,7]}})"), entity, world.scene, world.assets, world.registry);
    CHECK(world.scene.transform(entity).position == Vec3{9, 8, 7});
    CHECK(world.scene.transform(entity).scale == Vec3{1, 2, 0.5f});
    CHECK(quatDot(before, world.scene.transform(entity).rotation) > 0.99999f);
    CHECK(world.scene.component<PointLight>(entity)->intensity == 7.0f);
}

TEST_CASE("a patch merges into an object, adds a part the entity did not have, and takes a part away with null")
{
    World world;
    const EntityId entity = spawnEntity(everything(), world.scene, world.assets, world.registry);
    patchEntity(Json::parse(R"({"pointLight":{"intensity":1}})"), entity, world.scene, world.assets, world.registry);
    CHECK(world.scene.component<PointLight>(entity)->intensity == 1.0f);
    CHECK(world.scene.component<PointLight>(entity)->radius == doctest::Approx(4.5f)); // not mentioned: kept
    CHECK(world.scene.component<PointLight>(entity)->color.g == doctest::Approx(0.2f));

    patchEntity(Json::parse(R"({"pointLight":null,"mesh":null})"), entity, world.scene, world.assets, world.registry);
    CHECK_FALSE(world.scene.has<PointLight>(entity));
    CHECK_FALSE(world.scene.has<MeshRenderer>(entity));

    const EntityId bare = spawnEntity(Json::parse(R"({"name":"Bare"})"), world.scene, world.assets, world.registry);
    patchEntity(Json::parse(R"({"pointLight":{"radius":2},"mesh":"cube"})"), bare, world.scene, world.assets, world.registry);
    CHECK(world.scene.component<PointLight>(bare)->radius == 2.0f);
    CHECK(world.scene.has<MeshRenderer>(bare));
}

TEST_CASE("a patch that is refused changes nothing, not even the parts of it that were fine")
{
    World world;
    const EntityId entity = spawnEntity(everything(), world.scene, world.assets, world.registry);
    const Json before = entityToJson(world.scene, world.assets, entity).json;
    for (const char* bad : {R"({"transform":{"position":[5,5,5]},"collider":{"shape":"cone"}})", R"({"pointLight":{"radius":0}})", R"({"mesh":"no-such-mesh"})", R"({"name":"Other"})", R"({"parent":"x"})",
                            R"({"type":"Spin"})", R"({"nonsense":1})", R"("not an object")", R"({"rigidBody":{"mass":-1}})"}) {
        INFO("patch " << bad);
        CHECK_THROWS_AS(patchEntity(Json::parse(bad), entity, world.scene, world.assets, world.registry), std::runtime_error);
        CHECK(entityToJson(world.scene, world.assets, entity).json == before);
    }
}

TEST_CASE("a patch of the camera does not take the view away from the active camera, and an active one becomes it")
{
    World world;
    const EntityId main = spawnEntity(Json::parse(R"({"name":"Main","camera":{"fov":50}})"), world.scene, world.assets, world.registry);
    const EntityId other = spawnEntity(Json::parse(R"({"name":"Other","camera":{"fov":70,"active":false}})"), world.scene, world.assets, world.registry);
    CHECK(world.scene.activeCamera() == main);
    patchEntity(Json::parse(R"({"camera":{"fov":80}})"), other, world.scene, world.assets, world.registry);
    CHECK(world.scene.activeCamera() == main);
    CHECK(world.scene.component<CameraSettings>(other)->fovY.degrees() == doctest::Approx(80.0f));
    patchEntity(Json::parse(R"({"camera":{"active":true}})"), other, world.scene, world.assets, world.registry);
    CHECK(world.scene.activeCamera() == other);
}

TEST_CASE("a patch leaves no trial entity behind")
{
    World world;
    const EntityId entity = spawnEntity(everything(), world.scene, world.assets, world.registry);
    const size_t count = world.scene.entityCount();
    patchEntity(Json::parse(R"({"transform":{"position":[1,1,1]}})"), entity, world.scene, world.assets, world.registry);
    CHECK_THROWS_AS(patchEntity(Json::parse(R"({"collider":{"shape":"cone"}})"), entity, world.scene, world.assets, world.registry), std::runtime_error);
    CHECK(world.scene.entityCount() == count);
}
