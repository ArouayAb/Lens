// Integration: the world through the protocol, from a real engine: an entity is moved by a client and the next capture shows it (on the GPU), a spawn and an edit are told as events, an observer cannot edit, an entity that
// the game moves and one that a client moves do not disturb each other, and the camera of the session draws the capture.
#include <doctest/doctest.h>

#include <thread>
#include "InspectClient.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "platform/files/ImageIO.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    Json call(LensTest::InspectClient& tool, int id, const std::string& method, const Json& params = Json::object(), std::vector<Json>* events = nullptr)
    {
        return tool.call(Json({{"id", id}, {"method", method}, {"params", params}}).dump(), events);
    }

    // A floor, a cube and a camera that looks at both from above, so that a cube that moves changes the picture.
    void buildScene(Scene& scene, Assets& assets)
    {
        scene.create("Floor").setMesh(assets.cube());
        scene.transform(scene.find("Floor")) = {{0, -1.0f, 0}, Quat{}, {8, 0.1f, 8}};
        scene.create("Cube").setMesh(assets.cube());
        const EntityId camera = scene.create("Camera").setCamera({});
        scene.transform(camera).position = {0, 4, 6};
        scene.transform(camera).rotation = Quat::fromEuler(Angle::degrees(-30), Angle::degrees(0), Angle::degrees(0));
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({});
    }

    // `onFrame` is the game: it runs on the engine's thread in every frame, between beginFrame and endFrame.
    template <typename Drive, typename OnFrame = void (*)(EngineImpl&)>
    bool withEngine(Backend backend, Drive drive, OnFrame onFrame = [](EngineImpl&) {})
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = backend;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = true;
        std::unique_ptr<EngineImpl> engine;
        try {
            engine = std::make_unique<EngineImpl>(config);
        } catch (const std::exception& error) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
            return false;
        }
        buildScene(engine->scene(), engine->assets());
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool, *engine, path);
        });
        while (engine->beginFrame()) {
            onFrame(*engine);
            engine->endFrame();
        }
        client.join();
        return true;
    }

} // namespace

TEST_CASE("a client moves an entity and the next capture shows it with no restart, and the camera of the session draws the capture too")
{
    withEngine(Backend::Vulkan, [](LensTest::InspectClient& tool, EngineImpl&, const std::string&) {
        tool.controller();
        const auto capture = [&](int id) {
            const Json answer = call(tool, id, "capture.frame", {{"width", 160}, {"height", 90}});
            REQUIRE(answer.contains("result"));
            return answer["blobs"][0]["data"].get<std::string>();
        };
        const std::string before = capture(2);
        const Json cube = call(tool, 3, "world.get", {{"name", "Cube"}});
        REQUIRE(cube.contains("result"));
        const uint32_t entity = cube["result"]["entity"].get<uint32_t>();
        CHECK(call(tool, 4, "world.set", {{"entity", entity}, {"patch", {{"transform", {{"position", {2.5, 1, 0}}}}}}}).contains("result"));
        const std::string after = capture(5);
        CHECK(before != after); // the picture changed: the cube is somewhere else
        CHECK(capture(6) == after); // and it is stable
        CHECK(call(tool, 7, "world.set", {{"entity", entity}, {"patch", {{"transform", {{"position", {0, 0, 0}}}}}}}).contains("result"));
        CHECK(capture(8) == before); // put back: the first picture again, byte for byte

        CHECK(call(tool, 9, "camera.set", {{"position", {0, 9, 0.5}}, {"target", {0, 0, 0}}}).contains("result"));
        const std::string above = capture(10);
        CHECK(above != before); // seen from above
        CHECK(call(tool, 11, "camera.clear").contains("result"));
        CHECK(capture(12) == before);
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("an edit and a spawn are told as edit events, a refused edit is not, and the entity is found by the queries")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool, EngineImpl&, const std::string&) {
        tool.controller();
        std::vector<Json> events;
        const Json spawned = call(tool, 2, "world.spawn", {{"entry", {{"name", "Lamp"}, {"transform", {{"position", {3, 1, 0}}}}, {"pointLight", {{"intensity", 6}, {"radius", 4}}}}}}, &events);
        REQUIRE(spawned.contains("result"));
        const uint32_t lamp = spawned["result"]["entity"].get<uint32_t>();
        CHECK(call(tool, 3, "world.query", {{"near", {{"point", {3, 1, 0}}, {"radius", 0.5}}}}, &events)["result"]["hits"][0]["id"] == lamp);
        CHECK(call(tool, 4, "world.set", {{"entity", lamp}, {"patch", {{"pointLight", {{"intensity", 1}}}}}}, &events).contains("result"));
        CHECK(call(tool, 5, "world.get", {{"entity", lamp}}, &events)["result"]["entry"]["pointLight"]["intensity"] == 1);
        const Json refused = call(tool, 6, "world.set", {{"entity", lamp}, {"patch", {{"pointLight", {{"radius", 0}}}}}}, &events);
        CHECK(refused["error"]["name"] == "bad_params");
        CHECK(call(tool, 7, "world.destroy", {{"entity", lamp}}, &events).contains("result"));
        CHECK(call(tool, 8, "world.get", {{"entity", lamp}}, &events)["error"]["name"] == "bad_entity");

        const Json read = call(tool, 9, "events.read", {{"since", "0"}});
        std::vector<std::string> methods;
        for (const Json& event : read["result"]["events"]) {
            if (event["kind"] == "edit") methods.push_back(event["data"]["method"].get<std::string>());
        }
        CHECK(methods == std::vector<std::string>{"world.spawn", "world.set", "world.destroy"}); // the refused edit made no event
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("an observer can look at the world and cannot change it")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool, EngineImpl&, const std::string& path) {
        const Json hello = tool.call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"observer"}})");
        REQUIRE(hello["result"]["role"] == "observer");
        CHECK(call(tool, 2, "world.list", {{"limit", 5}}).contains("result"));
        CHECK(call(tool, 3, "camera.get").contains("result"));
        for (const char* method : {"world.set", "world.spawn", "world.destroy", "scene.load", "scene.save", "camera.set", "camera.follow", "camera.clear"}) {
            INFO("method " << method);
            CHECK(call(tool, 4, method, Json::object())["error"]["name"] == "forbidden");
        }
        LensTest::InspectClient controller(path); // an observer cannot end the engine: the controller does
        controller.controller();
        call(controller, 99, "session.quit");
    });
}

TEST_CASE("an entity the game moves each frame and a client that changes another member of it do not disturb each other")
{
    uint64_t frames = 0;
    EntityId gameOwned;
    withEngine(
        Backend::Null,
        [&](LensTest::InspectClient& tool, EngineImpl&, const std::string&) {
            tool.controller();
            const uint32_t entity = call(tool, 2, "world.get", {{"name", "Cube"}})["result"]["entity"].get<uint32_t>();
            for (int round = 0; round < 30; ++round) {
                // The client changes the scale and the light-free parts; the game keeps writing the position in every frame.
                CHECK(call(tool, 10 + round, "world.set", {{"entity", entity}, {"patch", {{"transform", {{"scale", {1.0 + round, 1, 1}}}}}}}).contains("result"));
                CHECK(call(tool, 50 + round, "session.step", {{"frames", 2}}).contains("result"));
            }
            const Json last = call(tool, 99, "world.get", {{"entity", entity}});
            CHECK(last["result"]["entry"]["transform"]["scale"] == Json::array({30.0, 1.0, 1.0})); // the client's last write is there, whole
            call(tool, 100, "session.quit");
        },
        [&](EngineImpl& engine) {
            if (gameOwned.isNull()) gameOwned = engine.scene().find("Cube");
            engine.scene().transform(gameOwned).position = {static_cast<float>(++frames), 0, 0};
        });
    REQUIRE_FALSE(gameOwned.isNull());
    CHECK(frames >= 60);
}
