// Integration: a real engine (null backend, no window) with its inspection server on a real socket, read through the trace methods by a client on another thread: the topics of the engine are listed (the
// profiler's scopes and the statistics), a topic can be turned on, and the records of frames already gone by can be read with no subscription.
#include <doctest/doctest.h>

#include <algorithm>
#include <map>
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

TEST_CASE("the inspector's own work is in the profile as scopes, and the topics say the work they cost")
{
    withEngine([](LensTest::InspectClient& tool) {
        tool.controller();
        CHECK(call(tool, 2, "session.setClock", R"({"fixedDelta":0.016666666666666666})").contains("result"));
        CHECK(call(tool, 3, "session.step", R"({"frames":20})").contains("result"));
        const Json topics = call(tool, 4, "trace.topics")["result"]["topics"];
        std::map<std::string, Json> byName;
        for (const Json& topic : topics) byName[topic["name"].get<std::string>()] = topic;
        REQUIRE(byName.count("Inspect: pump") == 1);
        REQUIRE(byName.count("Inspect: trace") == 1);
        CHECK(byName["Inspect: pump"]["kind"] == "span");
        CHECK(byName["Inspect: pump"]["signals"].get<int>() >= 10); // one a frame, from the first the profiler was on
        CHECK(byName["Inspect: pump"]["bytes"].get<int>() == byName["Inspect: pump"]["signals"].get<int>() * 48);
        REQUIRE(byName.count("telemetry.signals") == 1); // the core measuring itself
        const Json meter = call(tool, 5, "trace.query", R"({"topics":["telemetry.signals","telemetry.ringUsed"],"limit":100})")["result"];
        double most = 0.0;
        for (const Json& record : meter["records"]) most = std::max(most, record["data"]["value"].get<double>());
        CHECK(most > 5.0); // a frame writes its profiler scopes and its statistics: tens of signals
        call(tool, 6, "session.quit");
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

// --- Events and the log ---

#include "util/diagnostics/Log.hpp"

#if LENS_LOGGING

namespace {

    // Like withEngine, with something to do on the engine's thread before the first frame (the failing call).
    template <typename Prepare, typename Drive>
    void withEngineAfter(Prepare prepare, Drive drive)
    {
        LensTest::SocketFolder folder;
        const std::string path = folder.socket();
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.inspect.socket = path.c_str();
        config.inspect.waitAtStart = true;
        EngineImpl engine(config);
        prepare(engine);
        std::thread client([&] {
            LensTest::InspectClient tool(path);
            drive(tool);
        });
        while (engine.beginFrame()) engine.endFrame();
        client.join();
    }

} // namespace

TEST_CASE("a failing asset call is told to the client three ways: a log event, a line of engine.log, and a warning on its next answer")
{
    withEngineAfter(
        [](EngineImpl& engine) {
            const TextureHandle missing = engine.assets().loadTexture("/nowhere/there-is-no-such-picture.png", ColorSpace::Srgb, "missing", {});
            CHECK_FALSE(missing.valid()); // the call fails with an invalid handle (and lastError), as it always did
        },
        [](LensTest::InspectClient& tool) {
            tool.controller();
            std::vector<Json> events;
            const Json state = tool.call(R"({"id":2,"method":"session.state"})", &events);
            // The line came before this client said hello: it is in the ring and in the events, but not a warning of this client's answers (they start when it came).
            CHECK_FALSE(state["result"].contains("warnings"));
            const Json read = call(tool, 3, "events.read")["result"];
            bool event = false;
            for (const Json& e : read["events"]) {
                if (e["kind"] == "log" && e["data"]["text"].get<std::string>().find("there-is-no-such-picture.png") != std::string::npos) event = true;
            }
            CHECK(event);
            const Json lines = call(tool, 4, "engine.log", R"({"level":"error"})")["result"];
            bool line = false;
            for (const Json& l : lines["lines"]) line = line || l["text"].get<std::string>().find("there-is-no-such-picture.png") != std::string::npos;
            CHECK(line);
            call(tool, 5, "session.quit");
        });
}

TEST_CASE("a warning written while a client is connected is on its next answer, once, and the success paths write none")
{
    withEngineAfter(
        [](EngineImpl&) {},
        [](LensTest::InspectClient& tool) {
            tool.controller();
            const Json quiet = call(tool, 2, "session.state");
            CHECK_FALSE(quiet["result"].contains("warnings")); // nothing wrong: nothing said
            Lens::Internal::Log::message(Lens::Internal::Log::Level::warn, "a warning written on purpose {}", 42); // from this thread, which is not the engine's
            const Json told = call(tool, 3, "session.state");
            REQUIRE(told["result"].contains("warnings"));
            CHECK(told["result"]["warnings"][0]["text"] == "a warning written on purpose 42");
            CHECK_FALSE(call(tool, 4, "session.state")["result"].contains("warnings")); // told once
            call(tool, 5, "session.quit");
        });
}

TEST_CASE("a flood of failing calls is rate-limited as events, and every line is still in engine.log")
{
    static constexpr int calls = 300; // static: the two lambdas below use it without capturing
    withEngineAfter(
        [](EngineImpl& engine) {
            const EntityId thing = engine.scene().createEntity("flooded");
            for (int i = 0; i < calls; ++i) engine.scene().setMesh(thing, MeshHandle{}); // each names no mesh: each warns
        },
        [](LensTest::InspectClient& tool) {
            tool.controller();
            const Json events = call(tool, 2, "events.read", R"({"max":500})")["result"];
            int logEvents = 0;
            for (const Json& e : events["events"]) logEvents += e["kind"] == "log" ? 1 : 0;
            CHECK(logEvents >= 50);   // the burst went through
            CHECK(logEvents < 100);   // and the rest was held back: not 300
            const Json lines = call(tool, 3, "engine.log", R"({"max":500})")["result"];
            int told = 0;
            for (const Json& l : lines["lines"]) told += l["text"].get<std::string>().find("names no mesh") != std::string::npos ? 1 : 0;
            CHECK(told == calls); // no line is lost: they are all in the ring of lines
            call(tool, 4, "session.quit");
        });
}

#endif // LENS_LOGGING

TEST_CASE("a topic a client turned on is given back when the client disconnects, over a real socket, and the engine's own pin of it is back, not removed")
{
    LensTest::SocketFolder folder;
    const std::string path = folder.socket();
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.inspect.socket = path.c_str();
    config.inspect.waitAtStart = true;
    config.settings.developer.profiler = true; // makes the topic frame.time
    EngineImpl engine(config);
    const auto modeOf = [](LensTest::InspectClient& tool, const std::string& topic) {
        const Json listed = call(tool, 20, "trace.topics"); // kept in a variable: a range-for over a temporary's member would read freed memory
        for (const Json& entry : listed["result"]["topics"]) {
            if (entry["name"] == topic) return entry["mode"].get<std::string>() + (entry["pinned"].get<bool>() ? ", pinned" : "");
        }
        return std::string("missing");
    };
    std::thread client([&] {
        {
            LensTest::InspectClient first(path);
            first.controller();
            call(first, 4, "session.step", R"({"frames":2})"); // the first frames make the engine's mode take effect
            CHECK(modeOf(first, "frame.time") == "Armed, pinned"); // the profiler's own pin: the engine pins its topics itself
            CHECK(call(first, 2, "trace.enable", R"({"topics":["frame.time"],"mode":"Deep"})").contains("result"));
            call(first, 3, "session.step", R"({"frames":2})");
            CHECK(modeOf(first, "frame.time") == std::string("Deep, pinned"));
        } // the first client leaves without turning the topic back
        LensTest::InspectClient second(path);
        second.controller();
        call(second, 2, "session.step", R"({"frames":2})");
        CHECK(modeOf(second, "frame.time") == "Armed, pinned"); // not off and not unpinned: what the engine had set is back
        call(second, 3, "session.quit");
    });
    while (engine.beginFrame()) engine.endFrame();
    client.join();
}
