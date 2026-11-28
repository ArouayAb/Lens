// Integration: a real engine (null backend, no window) with its inspection server on a real socket, driven through the protocol by a client on another thread: it waits at frame 0, is stepped by an exact
// number of frames, gives the same hash when the same scene is stepped the same way (with physics), changes the hash when the scene differs, and quits when told to.
#include <doctest/doctest.h>

#include <atomic>
#include <thread>
#include "InspectClient.hpp"
#include "data/TestResources.hpp"
#include "engine/runtime/EngineImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    // A scene with a floor and a few boxes that fall and land: enough physics for a hash to mean something.
    void buildScene(Scene& scene, float dropHeight)
    {
        Collider floorShape;
        floorShape.size = {20, 0.5f, 20};
        floorShape.offset = {0, -0.5f, 0};
        RigidBody floorBody;
        floorBody.type = BodyType::Static;
        const EntityId floor = scene.createEntity("floor");
        scene.setCollider(floor, floorShape);
        scene.setRigidBody(floor, floorBody);
        for (int i = 0; i < 5; ++i) {
            const EntityId box = scene.createEntity(("box" + std::to_string(i)).c_str());
            scene.transform(box).position = {static_cast<float>(i) * 1.5f - 3.0f, dropHeight + static_cast<float>(i) * 0.7f, 0.0f};
            scene.setCollider(box, Collider{});
            scene.setRigidBody(box, RigidBody{});
        }
    }

    // Runs an engine on this thread with its server, while `drive` talks to it on another; the engine ends when the client quits it.
    template<typename Drive>
    void withEngine(float dropHeight, Drive drive, bool wait = true)
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = wait;
        EngineImpl engine(config);
        buildScene(engine.scene(), dropHeight);
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool, engine);
        });
        while (engine.beginFrame()) engine.endFrame();
        client.join();
    }

    // Steps `frames` frames from the start and returns the hash of everything.
    std::string hashAfter(float dropHeight, int frames)
    {
        std::string hash;
        withEngine(dropHeight, [&](LensTest::InspectClient& tool, EngineImpl&) {
            tool.controller();
            REQUIRE(tool.call(R"({"id":2,"method":"session.setClock","params":{"fixedDelta":0.016666666666666666}})").contains("result"));
            REQUIRE(tool.call(R"({"id":3,"method":"session.step","params":{"frames":)" + std::to_string(frames) + "}}").contains("result"));
            hash = tool.call(R"({"id":4,"method":"session.hash","params":{"scope":"all"}})")["result"]["hash"].get<std::string>();
            tool.call(R"({"id":5,"method":"session.quit"})");
        });
        return hash;
    }

} // namespace

TEST_CASE("a client drives an engine through the protocol: it waits at frame 0, steps 10 frames, reads the frame counter and quits it")
{
    uint64_t framesWhenHeld = 99;
    withEngine(2.0f, [&](LensTest::InspectClient& tool, EngineImpl& engine) {
        tool.controller();
        const Json before = tool.call(R"({"id":2,"method":"session.state"})")["result"];
        CHECK(before["state"] == "paused");
        CHECK(before["frame"] == "0");
        const Json stepped = tool.call(R"({"id":3,"method":"session.step","params":{"frames":10}})")["result"];
        CHECK(stepped["frames"] == 10);
        CHECK(stepped["frame"] == "10");
        framesWhenHeld = engine.frameCount();
        const Json after = tool.call(R"({"id":4,"method":"session.state"})")["result"];
        CHECK(after["state"] == "paused");
        CHECK(after["frame"] == "10");
        CHECK(tool.call(R"({"id":5,"method":"session.quit"})")["result"]["quitting"] == true);
    });
    CHECK(framesWhenHeld == 10); // the engine ran exactly ten frames: no more
}

TEST_CASE("the clock is exact during a step: ten frames of 1/50 s make time 0.2, and the real clock is back afterwards")
{
    withEngine(2.0f, [&](LensTest::InspectClient& tool, EngineImpl& engine) {
        tool.controller();
        const Json stepped = tool.call(R"({"id":2,"method":"session.step","params":{"frames":10,"delta":0.02}})")["result"];
        CHECK(stepped["time"].get<double>() == doctest::Approx(0.2));
        CHECK(engine.deltaTime() == doctest::Approx(0.02));
        const Json clock = tool.call(R"({"id":3,"method":"session.state"})")["result"];
        CHECK(clock["fixedClock"] == false);
        tool.call(R"({"id":4,"method":"session.quit"})");
    });
}

TEST_CASE("stepping the same scene by the same frames twice gives the same hash, physics included")
{
    const std::string first = hashAfter(2.0f, 120);
    const std::string second = hashAfter(2.0f, 120);
    CHECK(first.size() == 16);
    CHECK(first == second);
}

TEST_CASE("a different scene, or a different number of frames, gives a different hash")
{
    const std::string base = hashAfter(2.0f, 120);
    CHECK(base != hashAfter(3.0f, 120)); // the boxes started higher
    CHECK(base != hashAfter(2.0f, 90));  // and they are not in the same place at another frame
}

TEST_CASE("the physics hash changes while the bodies are moving")
{
    std::vector<std::string> hashes;
    withEngine(0.6f, [&](LensTest::InspectClient& tool, EngineImpl&) {
        tool.controller();
        tool.call(R"({"id":2,"method":"session.setClock","params":{"fixedDelta":0.016666666666666666}})");
        int id = 10;
        for (int round = 0; round < 3; ++round) {
            tool.call(R"({"id":)" + std::to_string(id++) + R"(,"method":"session.step","params":{"frames":20}})");
            hashes.push_back(tool.call(R"({"id":)" + std::to_string(id++) + R"(,"method":"session.hash","params":{"scope":"physics"}})")["result"]["hash"].get<std::string>());
        }
        tool.call(R"({"id":99,"method":"session.quit"})");
    });
    REQUIRE(hashes.size() == 3);
    CHECK(hashes[0] != hashes[1]); // still moving between frame 20 and frame 40
}

TEST_CASE("an engine that was not asked to wait runs by itself, and can be paused and stepped from outside")
{
    withEngine(
        2.0f,
        [&](LensTest::InspectClient& tool, EngineImpl&) {
            tool.controller();
            CHECK(tool.call(R"({"id":2,"method":"session.pause"})")["result"]["state"] == "paused");
            const uint64_t at = std::stoull(tool.call(R"({"id":3,"method":"session.state"})")["result"]["frame"].get<std::string>());
            CHECK(tool.call(R"({"id":4,"method":"session.step","params":{"frames":4}})")["result"]["frame"] == std::to_string(at + 4));
            tool.call(R"({"id":5,"method":"session.quit"})");
        },
        false);
}

TEST_CASE("an engine with no inspection configured opens no socket and runs as before")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    EngineImpl engine(config);
    for (int frame = 0; frame < 3; ++frame) {
        REQUIRE(engine.beginFrame());
        engine.endFrame();
    }
    CHECK(engine.frameCount() == 3);
}

TEST_CASE("an engine whose socket cannot be made is not made, and the error says what to do")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.inspect.socket = "/tmp/lens-no-such-folder-for-sockets/s";
    Engine* engine = createEngine(config);
    CHECK(engine == nullptr);
    CHECK(std::string(lastError()).find("cannot listen on") != std::string::npos);
    if (engine != nullptr) engine->release();
}

TEST_CASE("on the null backend the picture methods answer unsupported and say why, and the engine's numbers are still given")
{
    withEngine(2.0f, [&](LensTest::InspectClient& tool, EngineImpl&) {
        tool.controller();
        for (const char* request : {R"({"id":2,"method":"capture.frame"})", R"({"id":3,"method":"measure.pixel","params":{"x":0,"y":0}})"}) {
            const Json answer = tool.call(request);
            CHECK(answer["error"]["name"] == "unsupported");
            CHECK(answer["error"]["message"].get<std::string>().find("null backend") != std::string::npos);
        }
        CHECK(tool.call(R"({"id":4,"method":"measure.frame"})")["result"]["stats"].contains("fps"));
        tool.call(R"({"id":9,"method":"session.quit"})");
    });
}
