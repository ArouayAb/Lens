// Integration: plans run by a real engine through the socket: a plan of steps, captures, measures and assertions in one request on the GPU, the same plan twice gives the same results, a failing assertion stops the plan and
// names the step, and a plan that is cancelled midway leaves the engine paused.
#include <doctest/doctest.h>

#include <thread>
#include "InspectClient.hpp"
#include "engine/runtime/EngineImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    Json call(LensTest::InspectClient& tool, int id, const std::string& method, const Json& params = Json::object())
    {
        return tool.call(Json({{"id", id}, {"method", method}, {"params", params}}).dump());
    }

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

    // Runs an engine held at frame 0 while `drive` talks to it; returns false where the GPU is wanted and there is none.
    template <typename Drive>
    bool withEngine(Backend backend, Drive drive)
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
            drive(tool);
        });
        while (engine->beginFrame()) engine->endFrame();
        client.join();
        return true;
    }

    const char* clock60 = R"({"session":"setClock","params":{"fixedDelta":0.016666666666666666}})";

} // namespace

TEST_CASE("a plan of steps, captures, measures and assertions runs in one request on the GPU and returns every result")
{
    withEngine(Backend::Vulkan, [](LensTest::InspectClient& tool) {
        tool.controller();
        const Json plan = Json::parse(std::string(R"({"steps":[)") + clock60 + R"(,{"step":5},{"capture":"frame","params":{"width":160,"height":90}},
            {"measure":"region","params":{"width":160,"height":90,"rect":{"x":0,"y":0,"width":160,"height":90},"stat":["mean"]}},
            {"assert":"measure","params":{"width":160,"height":90,"rect":{"x":0,"y":0,"width":160,"height":90},"stat":"mean","min":0.001,"max":0.99}},
            {"set":{"entity":1,"patch":{"transform":{"position":[2,0,0]}}}},{"step":2},{"capture":"frame","params":{"width":160,"height":90}}]})");
        const Json answer = call(tool, 2, "plan.run", plan);
        REQUIRE(answer.contains("result"));
        const Json& result = answer["result"];
        CHECK(result["ok"] == true);
        CHECK(result["stepsRun"] == 8);
        CHECK(result["frame"] == "7");
        CHECK(result["results"][1]["result"]["frame"] == "5");
        CHECK(result["results"][4]["result"]["value"].get<double>() > 0.0);
        REQUIRE(answer["blobs"].size() == 2); // the two pictures, in one list
        CHECK(result["results"][2]["result"]["image"]["blob"] == 0);
        CHECK(result["results"][7]["result"]["image"]["blob"] == 1);
        CHECK(answer["blobs"][0]["data"] != answer["blobs"][1]["data"]); // the cube moved between them
        CHECK(call(tool, 3, "session.state")["result"]["state"] == "paused");
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("the same plan on the same scene gives the same results twice")
{
    std::vector<Json> answers;
    for (int run = 0; run < 2; ++run) {
        withEngine(Backend::Null, [&](LensTest::InspectClient& tool) {
            tool.controller();
            const Json plan = Json::parse(std::string(R"({"steps":[)") + clock60 + R"(,{"step":30},{"session":"hash"},{"set":{"entity":1,"patch":{"transform":{"position":[1,2,3]}}}},{"step":30},{"session":"hash"},{"world":"get","params":{"entity":1}}]})");
            answers.push_back(call(tool, 2, "plan.run", plan)["result"]);
            call(tool, 99, "session.quit");
        });
    }
    REQUIRE(answers.size() == 2);
    CHECK(answers[0]["ok"] == true);
    CHECK(answers[0] == answers[1]);
    CHECK(answers[0]["results"][2]["result"]["hash"] != answers[0]["results"][5]["result"]["hash"]); // the world changed between the two
}

TEST_CASE("a failing assertion stops the plan at that step and says which, and with onFail continue the plan goes on")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool) {
        tool.controller();
        const std::string failing = R"({"assert":"measure","params":{"rect":{"x":0,"y":0,"width":16,"height":16},"min":2}})"; // a number above 1 cannot be measured: and this engine draws nothing
        const Json stopped = call(tool, 2, "plan.run", Json::parse(std::string(R"({"steps":[{"step":1},)") + failing + R"(,{"step":1}]})"))["result"];
        CHECK(stopped["ok"] == false);
        CHECK(stopped["failedAt"] == 1);
        CHECK(stopped["stepsRun"] == 2);
        CHECK(stopped["results"][1]["error"]["code"] == "unsupported"); // the null backend cannot draw: told as the step's own error
        const Json continued = call(tool, 3, "plan.run", Json::parse(std::string(R"({"onFail":"continue","steps":[{"step":1},)") + failing + R"(,{"step":1}]})"))["result"];
        CHECK(continued["stepsRun"] == 3);
        CHECK(continued["failedAt"] == 1);
        CHECK(continued["frame"] == "3");
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("a plan that is wrong or asked of an engine that is not held is refused before anything runs")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool) {
        tool.controller();
        const Json wrong = call(tool, 2, "plan.run", Json::parse(R"({"steps":[{"step":1},{"session":"quit"}]})"));
        CHECK(wrong["error"]["name"] == "bad_params");
        CHECK(wrong["error"]["message"].get<std::string>().find("step 1") == 0);
        CHECK(call(tool, 3, "session.state")["result"]["frame"] == "0"); // nothing ran, not even the first step
        call(tool, 4, "session.run");
        CHECK(call(tool, 5, "plan.run", Json::parse(R"({"steps":[{"step":1}]})"))["error"]["name"] == "not_paused");
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("a plan that is cancelled midway answers cancelled with what it did and leaves the engine paused")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool) {
        tool.controller();
        tool.send(Json({{"id", 2}, {"method", "plan.run"}, {"params", Json::parse(R"({"steps":[{"set":{"entity":1,"patch":{}}},{"step":2000000},{"step":1}]})")}}).dump());
        std::this_thread::sleep_for(std::chrono::milliseconds(150)); // the long step is running
        tool.send(R"({"id":3,"method":"cancel","params":{"id":2}})");
        Json plan;
        Json cancel;
        bool havePlan = false;
        bool haveCancel = false;
        while (!havePlan || !haveCancel) {
            const auto line = tool.read(std::chrono::milliseconds(5000));
            REQUIRE(line.has_value());
            if (!line->contains("id")) continue;
            if ((*line)["id"] == 2) { plan = *line; havePlan = true; }
            if ((*line)["id"] == 3) { cancel = *line; haveCancel = true; }
        }
        REQUIRE(plan.contains("error"));
        CHECK(plan["error"]["name"] == "cancelled");
        CHECK(plan["error"]["data"]["state"] == "paused");
        CHECK(plan["error"]["data"]["stepsRun"] == 1);
        CHECK(call(tool, 4, "session.state")["result"]["state"] == "paused");
        CHECK(call(tool, 5, "world.list", {{"limit", 5}}).contains("result")); // the engine answers and is consistent
        call(tool, 99, "session.quit");
    });
}

TEST_CASE("a contact sheet of 12 frames is one image with the frame numbers, the same bytes again from the same start, and the engine is left paused")
{
    std::vector<std::string> sheets;
    for (int run = 0; run < 2; ++run) {
        const bool drawn = withEngine(Backend::Vulkan, [&](LensTest::InspectClient& tool) {
            tool.controller();
            REQUIRE(call(tool, 2, "session.setClock", {{"fixedDelta", 0.016666666666666666}}).contains("result"));
            const Json answer = call(tool, 3, "capture.sheet", {{"every", 4}, {"count", 12}, {"columns", 4}, {"width", 120}, {"height", 68}});
            REQUIRE(answer.contains("result"));
            CHECK(answer["result"]["frames"].size() == 12);
            CHECK(answer["result"]["frames"][11] == "44");
            CHECK(answer["result"]["frame"] == "44");
            CHECK(answer["result"]["columns"] == 4);
            CHECK(answer["result"]["rows"] == 3);
            CHECK(answer["result"]["width"] == 4 * (120 + 2) + 2);
            REQUIRE(answer["blobs"].size() == 1);
            sheets.push_back(answer["blobs"][0]["data"].get<std::string>());
            CHECK(call(tool, 4, "session.state")["result"]["state"] == "paused");
            CHECK(call(tool, 5, "session.state")["result"]["frame"] == "44");
            call(tool, 99, "session.quit");
        });
        if (!drawn) return;
    }
    REQUIRE(sheets.size() == 2);
    CHECK(sheets[0] == sheets[1]); // the same scene, the same clock: the same bytes
}

TEST_CASE("a sheet on the null backend says it cannot draw, before it steps anything")
{
    withEngine(Backend::Null, [](LensTest::InspectClient& tool) {
        tool.controller();
        const Json answer = call(tool, 2, "capture.sheet", {{"every", 2}, {"count", 3}});
        CHECK(answer["error"]["name"] == "unsupported");
        CHECK(call(tool, 3, "session.state")["result"]["frame"] == "0");
        call(tool, 99, "session.quit");
    });
}
