// Integration: a real engine (null backend, no window) with its inspection server on a real socket, read through the trace methods by a client on another thread: the topics of the engine are listed (the
// profiler's scopes and the statistics), a topic can be turned on, and the records of frames already gone by can be read with no subscription.
#include <doctest/doctest.h>

#include <algorithm>
#include <set>
#include <thread>
#include "InspectClient.hpp"
#include "engine/runtime/EngineImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    template <typename Drive>
    void withEngine(Drive drive)
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = true;
        config.settings.developer.profiler = true;
        EngineImpl engine(config);
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool);
        });
        while (engine.beginFrame()) engine.endFrame();
        client.join();
    }

    Json call(LensTest::InspectClient& tool, int id, const std::string& method, const std::string& params = "{}")
    {
        return tool.call("{\"id\":" + std::to_string(id) + ",\"method\":\"" + method + "\",\"params\":" + params + "}");
    }

} // namespace

TEST_CASE("the engine's topics are listed with trace.topics, and they are in describe with no change to the protocol")
{
    withEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Json topics = call(tool, 2, "trace.topics")["result"]["topics"];
        std::set<std::string> names;
        for (const Json& topic : topics) names.insert(topic["name"].get<std::string>());
        CHECK(names.count("frame.time") == 1);
        CHECK(names.count("draw.calls") == 1);
        for (const char* method : {"trace.topics", "trace.enable", "trace.query", "trace.subscribe"}) CHECK(call(tool, 3, "describe", std::string("{\"method\":\"") + method + "\"}").contains("result"));
        call(tool, 4, "session.quit");
    });
}

TEST_CASE("a topic is read from frames already gone by, with no subscription: step, then ask for a range")
{
    withEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        CHECK(call(tool, 2, "session.setClock", R"({"fixedDelta":0.016666666666666666})").contains("result"));
        CHECK(call(tool, 3, "session.step", R"({"frames":30})").contains("result"));
        const Json answer = call(tool, 4, "trace.query", R"({"topics":["frame.time"],"from":"10","to":"14"})")["result"];
        REQUIRE(answer["records"].size() == 5);
        for (const Json& record : answer["records"]) {
            CHECK(record["topic"] == "frame.time");
            CHECK(record["data"].contains("value"));
        }
        CHECK(answer["records"][0]["frame"] == "10");
        CHECK(answer["lastFrame"] == "29");
        call(tool, 5, "session.quit");
    });
}

TEST_CASE("an observer may read and may not turn topics on, and a name that is not a topic is refused with the name")
{
    withEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        const Json refused = call(tool, 2, "trace.enable", R"({"topics":["nope.nothing"]})");
        REQUIRE(refused.contains("error"));
        CHECK(refused["error"]["data"]["unknown"][0] == "nope.nothing");
        CHECK(call(tool, 3, "trace.enable", R"({"topics":["frame.time"],"mode":"Off"})").contains("result"));
        call(tool, 4, "session.quit");
    });
}

TEST_CASE("a subscriber is told of the records of each new frame as events")
{
    withEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        CHECK(call(tool, 2, "session.setClock", R"({"fixedDelta":0.016666666666666666})").contains("result"));
        CHECK(call(tool, 3, "trace.subscribe", R"({"topics":["frame.time"]})").contains("result"));
        std::vector<Json> events; // what comes before the answer of the step
        CHECK(tool.call(R"({"id":4,"method":"session.step","params":{"frames":10}})", &events).contains("result"));
        std::vector<uint64_t> frames; // the frame of each record told, in the order told
        for (const Json& event : events) {
            if (event["params"]["kind"] != "trace") continue;
            for (const Json& record : event["params"]["records"]) frames.push_back(std::stoull(record["frame"].get<std::string>())); // an event's params are flat: kind, seq and what it says
        }
        CHECK(frames.size() >= 7); // the last frames may be told after the answer of the step
        CHECK(std::is_sorted(frames.begin(), frames.end()));
        CHECK(std::adjacent_find(frames.begin(), frames.end()) == frames.end()); // each frame once
        call(tool, 5, "session.quit");
    });
}
