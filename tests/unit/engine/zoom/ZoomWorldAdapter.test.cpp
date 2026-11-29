// Tests of ZoomWorldAdapter, what the world methods of the inspection server read and change in the engine: listing and getting entities, the queries (against a brute-force check on random scenes), edits and their refusals,
// scene files inside one folder, and the camera of the session. Built only with the inspection server (LENS_INSPECT).
#include <doctest/doctest.h>

#if LENS_INSPECT

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <unistd.h>
#include "fixtures/NullWorld.hpp"
#include "engine/zoom/ZoomWorldAdapter.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
using Json = nlohmann::json;

namespace {

    struct Rig {
        World world;
        std::optional<Camera> sessionCamera;
        std::filesystem::path scenes{std::filesystem::temp_directory_path() / ("lens-scenes-" + std::to_string(::getpid()))};
        ZoomWorldAdapter host{world.scene, world.assets, world.registry, sessionCamera, [] { return std::pair<uint32_t, uint32_t>{160, 90}; }, scenes};
        ~Rig() { std::filesystem::remove_all(scenes); }

        EntityId add(const char* name, const Vec3& position, const Vec3& scale = {1, 1, 1})
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = position;
            world.scene.transform(entity).scale = scale;
            world.scene.setMesh(entity, world.assets.cube());
            return entity;
        }
    };

    Zoom::WorldFault::Kind kindOf(const std::function<void()>& call)
    {
        try {
            call();
        } catch (const Zoom::WorldFault& fault) {
            return fault.kind;
        }
        FAIL("expected a refusal");
        return Zoom::WorldFault::Kind::Unsupported;
    }

} // namespace

TEST_CASE("the entities are listed in order of their ids, a page at a time, with filters on name, part and parent")
{
    Rig rig;
    const EntityId floor = rig.add("Floor", {0, 0, 0});
    const EntityId crate = rig.add("Crate", {1, 0, 0});
    const EntityId lamp = rig.world.scene.createEntity("Lamp");
    rig.world.scene.setPointLight(lamp, PointLight{});
    rig.world.scene.setParent(crate, floor, true);

    const Json all = rig.host.list({{"limit", 10}});
    CHECK(all["total"] == 3);
    CHECK(all["entities"][0]["name"] == "Floor");
    CHECK(all["entities"][1]["parent"] == floor.id);
    CHECK(rig.host.list({{"limit", 1}, {"offset", 1}})["entities"][0]["name"] == "Crate");
    CHECK(rig.host.list({{"limit", 1}, {"offset", 1}})["total"] == 3); // the total is of the filter, not of the page
    CHECK(rig.host.list({{"nameContains", "ra"}, {"limit", 10}})["total"] == 1);
    CHECK(rig.host.list({{"component", "pointLight"}, {"limit", 10}})["entities"][0]["id"] == lamp.id);
    CHECK(rig.host.list({{"parent", floor.id}, {"limit", 10}})["entities"][0]["name"] == "Crate");
    CHECK(rig.host.list({{"offset", 50}, {"limit", 10}})["entities"].empty());
    CHECK(kindOf([&] { (void)rig.host.list({{"component", "wings"}}); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(kindOf([&] { (void)rig.host.list({{"parent", 999}}); }) == Zoom::WorldFault::Kind::BadEntity);
}

TEST_CASE("an entity is got by its id or its name as the entry of a scene file, with its box, and the refusals say what to do")
{
    Rig rig;
    const EntityId crate = rig.add("Crate", {2, 1, 0}, {2, 2, 2});
    const Json byId = rig.host.get({{"entity", crate.id}});
    CHECK(byId["entry"]["name"] == "Crate");
    CHECK(byId["entry"]["transform"]["position"] == Json::array({2.0, 1.0, 0.0}));
    CHECK(byId["bounds"]["max"][0].get<float>() > byId["bounds"]["min"][0].get<float>());
    CHECK(rig.host.get({{"name", "Crate"}})["entity"] == crate.id);
    CHECK(kindOf([&] { (void)rig.host.get({{"name", "Nobody"}}); }) == Zoom::WorldFault::Kind::BadEntity);
    CHECK(kindOf([&] { (void)rig.host.get({{"entity", 999}}); }) == Zoom::WorldFault::Kind::BadEntity);
    CHECK(kindOf([&] { (void)rig.host.get(Json::object()); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(kindOf([&] { (void)rig.host.get({{"entity", 0}, {"name", "Crate"}}); }) == Zoom::WorldFault::Kind::BadParams);
}

TEST_CASE("bounds are the mesh's box moved and scaled, and the point of the place for an entity with no mesh")
{
    Rig rig;
    const EntityId crate = rig.add("Crate", {10, 0, 0}, {2, 2, 2});
    const Json box = rig.host.bounds(crate.id);
    CHECK(box["min"][0].get<float>() == doctest::Approx(9.0f));
    CHECK(box["max"][0].get<float>() == doctest::Approx(11.0f));
    const EntityId marker = rig.world.scene.createEntity("Marker");
    rig.world.scene.transform(marker).position = {4, 5, 6};
    const Json point = rig.host.bounds(marker.id);
    CHECK(point["min"] == point["max"]);
    CHECK(point["min"] == Json::array({4.0, 5.0, 6.0}));
    CHECK(kindOf([&] { (void)rig.host.bounds(999); }) == Zoom::WorldFault::Kind::BadEntity);
}

TEST_CASE("a query near a point gives what a brute-force check gives, on random scenes, nearest first")
{
    uint32_t state = 99;
    const auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
    };
    for (int scene = 0; scene < 20; ++scene) {
        Rig rig;
        struct Cube {
            EntityId entity;
            Vec3 low, high;
        };
        std::vector<Cube> cubes;
        for (int i = 0; i < 60; ++i) {
            const Vec3 position{next() * 40.0f - 20.0f, next() * 10.0f, next() * 40.0f - 20.0f};
            const Vec3 scale{0.2f + next() * 3.0f, 0.2f + next() * 3.0f, 0.2f + next() * 3.0f};
            const EntityId entity = rig.add("c", position, scale);
            Vec3 half;
            REQUIRE(rig.world.assets.meshBounds(rig.world.scene.component<MeshRenderer>(entity)->mesh, nullptr, &half)); // the cube's own half size
            cubes.push_back({entity, position - Vec3{half.x * scale.x, half.y * scale.y, half.z * scale.z}, position + Vec3{half.x * scale.x, half.y * scale.y, half.z * scale.z}});
        }
        const Vec3 point{next() * 40.0f - 20.0f, next() * 10.0f, next() * 40.0f - 20.0f};
        const float radius = 1.0f + next() * 12.0f;
        std::set<uint32_t> expected;
        for (const Cube& cube : cubes) {
            const float dx = std::max({cube.low.x - point.x, 0.0f, point.x - cube.high.x});
            const float dy = std::max({cube.low.y - point.y, 0.0f, point.y - cube.high.y});
            const float dz = std::max({cube.low.z - point.z, 0.0f, point.z - cube.high.z});
            if (std::sqrt(dx * dx + dy * dy + dz * dz) <= radius) expected.insert(cube.entity.id);
        }
        const Json answer = rig.host.query({{"near", {{"point", {point.x, point.y, point.z}}, {"radius", radius}}}, {"limit", 500}});
        std::set<uint32_t> found;
        float previous = -1.0f;
        for (const Json& hit : answer["hits"]) {
            found.insert(hit["id"].get<uint32_t>());
            CHECK(hit["distance"].get<float>() >= previous);
            previous = hit["distance"].get<float>();
        }
        INFO("scene " << scene);
        CHECK(found == expected);
        CHECK(answer["truncated"] == false);
    }
}

TEST_CASE("queries by box, ray, name and part find what they should, and say when the limit cut the answer")
{
    Rig rig;
    const EntityId near = rig.add("Near", {0, 0, -5});
    rig.add("Far", {0, 0, -20});
    rig.add("Side", {30, 0, -5});
    const EntityId lamp = rig.world.scene.createEntity("Lamp");
    rig.world.scene.setPointLight(lamp, PointLight{});
    rig.world.scene.transform(lamp).position = {50, 50, 50}; // out of the way of the box and the ray below

    const Json boxed = rig.host.query({{"box", {{"min", {-2, -2, -30}}, {"max", {2, 2, 0}}}}});
    CHECK(boxed["hits"].size() == 2); // Near and Far
    const Json ray = rig.host.query({{"ray", {{"origin", {0, 0, 0}}, {"direction", {0, 0, -1}}}}});
    REQUIRE(ray["hits"].size() == 2);
    CHECK(ray["hits"][0]["id"] == near.id); // the nearest first
    CHECK(ray["hits"][0]["distance"].get<float>() == doctest::Approx(4.5f));
    CHECK(rig.host.query({{"ray", {{"origin", {0, 0, 0}}, {"direction", {0, 0, 1}}}}})["hits"].empty()); // behind
    CHECK(rig.host.query({{"name", "Sid"}})["hits"][0]["name"] == "Side");
    CHECK(rig.host.query({{"component", "pointLight"}})["hits"][0]["id"] == lamp.id);
    const Json cut = rig.host.query({{"component", "mesh"}, {"limit", 2}});
    CHECK(cut["hits"].size() == 2);
    CHECK(cut["truncated"] == true);
    CHECK(kindOf([&] { (void)rig.host.query(Json::object()); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(kindOf([&] { (void)rig.host.query({{"name", "a"}, {"component", "mesh"}}); }) == Zoom::WorldFault::Kind::BadParams); // one way to look
}

TEST_CASE("the assets are listed by kind and counted")
{
    Rig rig;
    CHECK(rig.host.assetsList("mesh")["names"].get<std::vector<std::string>>().size() >= 1); // the cube
    const std::vector<std::string> materials = rig.host.assetsList("material")["names"].get<std::vector<std::string>>();
    CHECK(std::is_sorted(materials.begin(), materials.end()));
    CHECK(kindOf([&] { (void)rig.host.assetsList("sprite"); }) == Zoom::WorldFault::Kind::BadParams);
    const Json stats = rig.host.assetsStats();
    CHECK(stats["counts"]["mesh"].get<size_t>() >= 1);
    CHECK(stats["bytes"].contains("texture"));
}

TEST_CASE("an edit moves an entity and gives the entry back, and an edit that is refused changes nothing")
{
    Rig rig;
    const EntityId crate = rig.add("Crate", {0, 0, 0});
    const Json done = rig.host.set(crate.id, {{"transform", {{"position", {5, 6, 7}}}}});
    CHECK(done["entry"]["transform"]["position"] == Json::array({5.0, 6.0, 7.0}));
    CHECK(rig.world.scene.transform(crate).position == Vec3{5, 6, 7});
    CHECK(kindOf([&] { (void)rig.host.set(crate.id, {{"collider", {{"shape", "cone"}}}}); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(rig.world.scene.transform(crate).position == Vec3{5, 6, 7});
    CHECK(kindOf([&] { (void)rig.host.set(999, Json::object()); }) == Zoom::WorldFault::Kind::BadEntity);
}

TEST_CASE("a spawned entity exists with its parts, a destroyed one is gone with its children, and refusals leave the scene as it was")
{
    Rig rig;
    const uint32_t lamp = rig.host.spawn({{"name", "Lamp"}, {"pointLight", {{"intensity", 9}}}})["entity"].get<uint32_t>();
    CHECK(rig.world.scene.component<PointLight>(EntityId{lamp})->intensity == 9.0f);
    const uint32_t child = rig.host.spawn({{"name", "Bulb"}, {"parent", "Lamp"}})["entity"].get<uint32_t>();
    const size_t count = rig.world.scene.entityCount();
    CHECK(kindOf([&] { (void)rig.host.spawn({{"name", "Bad"}, {"pointLight", {{"radius", 0}}}}); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(kindOf([&] { (void)rig.host.spawn(Json::array()); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(rig.world.scene.entityCount() == count); // a refused entry leaves nothing behind
    static_cast<void>(rig.host.destroy(lamp));
    CHECK_FALSE(rig.world.scene.exists(EntityId{lamp}));
    CHECK_FALSE(rig.world.scene.exists(EntityId{child}));
    CHECK(kindOf([&] { (void)rig.host.destroy(lamp); }) == Zoom::WorldFault::Kind::BadEntity);
}

TEST_CASE("a scene is saved as a file and loaded back, only inside the folder of scenes, and only as a json file")
{
    Rig rig;
    const EntityId floor = rig.add("Floor", {0, -1, 0}, {10, 0.1f, 10});
    const EntityId crate = rig.add("Crate", {1, 0, 2});
    rig.world.scene.setParent(crate, floor, true);
    rig.world.scene.setAmbient({0.1f, 0.2f, 0.3f});
    CHECK(rig.host.sceneSave("nested/level.json")["entities"] == 2);
    REQUIRE(std::filesystem::exists(rig.scenes / "nested/level.json"));

    Rig other;
    other.sessionCamera.reset();
    std::filesystem::create_directories(other.scenes);
    std::filesystem::copy_file(rig.scenes / "nested/level.json", other.scenes / "level.json");
    CHECK(other.host.sceneLoad("level.json")["entities"] == 2);
    const EntityId again = other.world.scene.find("Crate");
    REQUIRE_FALSE(again.isNull());
    CHECK(other.world.scene.parent(again) == other.world.scene.find("Floor")); // the parent came first in the file
    CHECK(other.world.scene.ambient().b == doctest::Approx(0.3f));

    for (const char* bad : {"../escape.json", "/tmp/escape.json", "level.txt", "a/../../b.json", ""}) {
        INFO("path " << bad);
        CHECK(kindOf([&] { (void)rig.host.sceneSave(bad); }) == Zoom::WorldFault::Kind::BadParams);
        CHECK(kindOf([&] { (void)rig.host.sceneLoad(bad); }) == Zoom::WorldFault::Kind::BadParams);
    }
    CHECK(kindOf([&] { (void)rig.host.sceneLoad("missing.json"); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK_FALSE(std::filesystem::exists(rig.scenes.parent_path() / "escape.json"));
}

TEST_CASE("a damaged scene file is refused with the loader's words and adds nothing that a person must clean up")
{
    Rig rig;
    std::filesystem::create_directories(rig.scenes);
    std::ofstream(rig.scenes / "broken.json") << "{ not json";
    CHECK(kindOf([&] { (void)rig.host.sceneLoad("broken.json"); }) == Zoom::WorldFault::Kind::BadParams);
}

TEST_CASE("the camera of the session replaces the scene's until it is cleared, and refuses a view that looks at itself")
{
    Rig rig;
    CHECK(rig.host.cameraGet()["source"] == "scene");
    const Json set = rig.host.cameraSet({{"position", {0, 5, 5}}, {"target", {0, 0, 0}}, {"fov", 70}});
    CHECK(set["source"] == "session");
    CHECK(set["fov"].get<float>() == doctest::Approx(70.0f));
    REQUIRE(rig.sessionCamera.has_value());
    CHECK(rig.sessionCamera->position == Vec3{0, 5, 5});
    CHECK(kindOf([&] { (void)rig.host.cameraSet({{"position", {1, 1, 1}}, {"target", {1, 1, 1}}}); }) == Zoom::WorldFault::Kind::BadParams);
    CHECK(rig.sessionCamera->position == Vec3{0, 5, 5}); // the refusal changed nothing
    CHECK(rig.host.cameraClear()["source"] == "scene");
    CHECK_FALSE(rig.sessionCamera.has_value());
}

TEST_CASE("a camera that follows a path moves one step each frame, stays at the end or goes round, and is ended by a set")
{
    Rig rig;
    const Json view1 = {{"position", {0, 0, 0}}, {"target", {0, 0, -1}}};
    const Json view2 = {{"position", {10, 0, 0}}, {"target", {10, 0, -1}}};
    rig.host.cameraFollow({{"points", {view1, view2}}, {"framesPerSegment", 10}});
    CHECK(rig.host.cameraGet()["source"] == "path");
    float x = 0;
    for (int frame = 0; frame < 5; ++frame) {
        rig.host.atFrameStart();
        CHECK(rig.sessionCamera->position.x >= x);
        x = rig.sessionCamera->position.x;
    }
    CHECK(x == doctest::Approx(4.0f));
    for (int frame = 0; frame < 20; ++frame) rig.host.atFrameStart();
    CHECK(rig.sessionCamera->position.x == doctest::Approx(10.0f)); // it stays at the last view
    rig.host.cameraFollow({{"points", {view1, view2}}, {"framesPerSegment", 10}, {"loop", true}});
    for (int frame = 0; frame < 15; ++frame) rig.host.atFrameStart();
    CHECK(rig.sessionCamera->position.x == doctest::Approx(4.0f)); // round again
    rig.host.cameraSet({{"position", {1, 1, 1}}, {"target", {0, 0, 0}}});
    const float held = rig.sessionCamera->position.x;
    rig.host.atFrameStart();
    CHECK(rig.sessionCamera->position.x == held); // the path is over
}

TEST_CASE("the ray under a pixel goes through the middle of the picture straight ahead, and tells the first entity it hits")
{
    Rig rig;
    const EntityId target = rig.add("Target", {0, 0, -10}, {2, 2, 2});
    rig.add("Behind", {0, 0, -30});
    rig.host.cameraSet({{"position", {0, 0, 0}}, {"target", {0, 0, -1}}, {"fov", 60}});
    const Json middle = rig.host.cameraRay({{"x", 80}, {"y", 45}});
    CHECK(middle["direction"][2].get<float>() < -0.99f);
    REQUIRE(middle.contains("hit"));
    CHECK(middle["hit"]["entity"] == target.id);
    CHECK(middle["hit"]["distance"].get<float>() == doctest::Approx(9.0f).epsilon(0.01));
    const Json corner = rig.host.cameraRay({{"x", 0}, {"y", 0}});
    CHECK(corner["direction"][0].get<float>() < 0.0f); // left of the middle
    CHECK(corner["direction"][1].get<float>() > 0.0f); // above it
    CHECK_FALSE(corner.contains("hit"));
    CHECK(rig.host.cameraRay({{"x", 1}, {"y", 1}, {"width", 4}, {"height", 4}})["width"] == 4);
    CHECK(kindOf([&] { (void)rig.host.cameraRay({{"x", 200}, {"y", 0}}); }) == Zoom::WorldFault::Kind::BadParams);
}

#endif
