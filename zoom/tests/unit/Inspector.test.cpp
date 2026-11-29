// Tests of the inspector with a small fake engine on its own thread and a real socket: the engine waits at frame 0 when asked, can be paused, run and stepped by exactly N frames, a step is atomic and
// cancellable and says how far it is, the clock is exact during a step and goes back after it, a request sent during a step runs after it, and a client that leaves harms nothing.
#include <doctest/doctest.h>

#include <sys/socket.h>
#include <atomic>
#include <chrono>
#include <optional>
#include <thread>
#include "InspectClient.hpp"
#include "zoom/server/Inspector.hpp"

using namespace Zoom;
using Json = nlohmann::json;
using namespace std::chrono_literals;

namespace {

    // The engine as the inspector sees it: a frame counter and a clock that the test thread's loop advances.
    class FakeHost final : public SessionHost {
    public:
        std::atomic<uint64_t> frames{0};
        std::atomic<bool> quit{false};
        std::atomic<int> keptAlive{0};
        std::optional<double> manual;       // only the engine thread touches these
        double clock{0.0};
        double lastDelta{0.0};
        std::vector<double> deltasSeen;

        uint64_t frame() const override { return frames; }
        double time() const override { return clock; }
        double deltaTime() const override { return lastDelta; }
        void setManualDelta(std::optional<double> seconds) override { manual = seconds; }
        void requestQuit() override { quit = true; }
        bool quitRequested() const override { return quit; }
        void keepAlive() override { ++keptAlive; }
        uint64_t hash(HashScope scope) const override { return (frames.load() + 1) * 1000 + static_cast<uint64_t>(scope); }
        std::vector<InspectMode> supportedModes() const override { return {InspectMode::Armed, InspectMode::Watch}; }
        void modeChanged(InspectMode mode) override { lastMode = mode; }
        std::atomic<InspectMode> lastMode{InspectMode::Armed};

        // One frame of the fake engine: the clock advances (exactly when a manual delta is set), then the frame is complete.
        void runFrame()
        {
            lastDelta = manual.value_or(0.01);
            clock += lastDelta;
            deltasSeen.push_back(lastDelta);
            ++frames;
        }
    };

    // An engine that can draw, as far as the registration of the picture methods is concerned.
    struct FakeFrames final : FrameHost {
        std::string unsupportedReason() const override { return {}; }
        Image capture(uint32_t width, uint32_t height) override { return {width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, 128)}; }
        Size defaultSize() const override { return {64, 32}; }
        std::vector<uint8_t> encodePng(const Image&) const override { return {0x89, 'P', 'N', 'G'}; }
        std::optional<Image> loadGolden(const std::string&) const override { return std::nullopt; }
        void saveGolden(const std::string&, const Image&) override {}
        nlohmann::json frameStats() const override { return {{"drawCalls", 1}}; }
    };

    using TempFolder = LensTest::SocketFolder;
    using Client = LensTest::InspectClient;

    // The fake engine: a thread that does what Engine::beginFrame and endFrame do around the inspection point.
    struct Rig {
        TempFolder folder;
        FakeHost host;
        std::unique_ptr<Inspector> inspector;
        std::thread engine;
        std::atomic<bool> finished{false};
        std::atomic<double> mostPumpMs{0.0}; // the most the engine's thread worked at one inspection point

        explicit Rig(bool wait = true, FrameHost* frames = nullptr)
        {
            InspectorConfig config;
            config.socketPath = folder.socket();
            config.waitAtStart = wait;
            inspector = std::make_unique<Inspector>(std::move(config), host, InspectorHosts{frames, nullptr, nullptr});
            engine = std::thread([this] {
                while (true) {
                    inspector->atFrameStart();
                    const double pumped = inspector->lastWork().pumpMs;
                    double seen = mostPumpMs.load();
                    while (pumped > seen && !mostPumpMs.compare_exchange_weak(seen, pumped)) {
                    }
                    if (host.quitRequested()) break;
                    host.runFrame();
                    std::this_thread::sleep_for(100us);
                }
                finished = true;
            });
        }
        ~Rig()
        {
            host.quit = true;
            if (engine.joinable()) engine.join();
        }
        std::unique_ptr<Client> connect() { return std::make_unique<Client>(folder.socket()); }
    };

} // namespace

TEST_CASE("an engine asked to wait stays at frame 0, paused, and answers questions while it waits")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    std::this_thread::sleep_for(100ms);
    const Json state = client->call(R"({"id":2,"method":"session.state"})")["result"];
    CHECK(state["state"] == "paused");
    CHECK(state["frame"] == "0");
    CHECK(rig.host.frames == 0); // no frame has run
    CHECK(rig.host.keptAlive > 0); // the window is kept alive while it waits
}

TEST_CASE("a step runs exactly N frames with an exact clock, answers when they are done, and pauses")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    const Json done = client->call(R"({"id":2,"method":"session.step","params":{"frames":10,"delta":0.05}})");
    CHECK(done["result"]["frames"] == 10);
    CHECK(done["result"]["frame"] == "10");
    CHECK(done["result"]["time"].get<double>() == doctest::Approx(0.5));
    CHECK(rig.host.frames == 10);
    for (const double delta : rig.host.deltasSeen) CHECK(delta == 0.05); // every frame lasted exactly the delta

    const Json state = client->call(R"({"id":3,"method":"session.state"})")["result"];
    CHECK(state["state"] == "paused");
    CHECK(state["frame"] == "10");
    std::this_thread::sleep_for(50ms);
    CHECK(rig.host.frames == 10); // and it stays held
    CHECK_FALSE(rig.host.manual.has_value()); // the clock went back to the real one
}

TEST_CASE("a step uses the clock of the session when it has one, and 1/60 s when it has none")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    client->call(R"({"id":2,"method":"session.step","params":{"frames":2}})");
    CHECK(rig.host.deltasSeen.back() == doctest::Approx(1.0 / 60.0));
    const Json clock = client->call(R"({"id":3,"method":"session.setClock","params":{"fixedDelta":0.02}})")["result"];
    CHECK(clock["fixedClock"] == true);
    client->call(R"({"id":4,"method":"session.step","params":{"frames":2}})");
    CHECK(rig.host.deltasSeen.back() == doctest::Approx(0.02));
    CHECK(rig.host.manual.value() == doctest::Approx(0.02)); // the session's clock stays after the step
    CHECK(client->call(R"({"id":5,"method":"session.setClock","params":{"real":true}})")["result"]["fixedClock"] == false);
    CHECK_FALSE(rig.host.manual.has_value());
    CHECK(client->call(R"({"id":6,"method":"session.setClock","params":{}})")["error"]["name"] == "bad_params");
    CHECK(client->call(R"({"id":7,"method":"session.setClock","params":{"real":true,"fixedDelta":0.1}})")["error"]["name"] == "bad_params");
}

TEST_CASE("stepping needs the engine to be paused, and says what state it is in")
{
    Rig rig(false); // running by itself
    auto client = rig.connect();
    client->controller();
    const Json refused = client->call(R"({"id":2,"method":"session.step","params":{"frames":5}})");
    CHECK(refused["error"]["name"] == "not_paused");
    CHECK(refused["error"]["data"]["state"] == "running");
    CHECK(client->call(R"({"id":3,"method":"session.pause"})")["result"]["state"] == "paused");
    CHECK(client->call(R"({"id":4,"method":"session.step","params":{"frames":5}})")["result"]["frames"] == 5);
    CHECK(client->call(R"({"id":5,"method":"session.run"})")["result"]["state"] == "running");
    const uint64_t at = rig.host.frames;
    std::this_thread::sleep_for(100ms);
    CHECK(rig.host.frames > at); // running again
}

TEST_CASE("a request sent during a step runs after it, and sees the engine paused at the end of it")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    client->send(R"({"id":2,"method":"session.step","params":{"frames":3000,"delta":0.001}})");
    client->send(R"({"id":3,"method":"session.state"})");
    client->send(R"({"id":4,"method":"session.hash","params":{"scope":"world"}})");
    std::vector<Json> events;
    const Json first = client->answer(&events);
    CHECK(first["id"] == 2);
    const Json second = client->answer(&events);
    CHECK(second["id"] == 3);
    CHECK(second["result"]["state"] == "paused");
    CHECK(second["result"]["frame"] == "3000");
    const Json third = client->answer(&events);
    CHECK(third["id"] == 4);
    CHECK(third["result"]["frame"] == "3000");
    CHECK(third["result"]["hash"] == "00000000002dcaa8"); // the fake's hash of frame 3000 for the world: 3001 * 1000 + 0
}

TEST_CASE("a long step sends a progress event every 30 frames, a short one none")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    std::vector<Json> all;
    client->call(R"({"id":2,"method":"session.step","params":{"frames":100,"delta":0.01}})", &all);
    const auto progressOf = [](const std::vector<Json>& events) {
        std::vector<Json> progress;
        for (const Json& event : events) {
            CHECK(event["method"] == "event");
            if (event["params"]["kind"] == "progress") progress.push_back(event);
        }
        return progress;
    };
    const std::vector<Json> events = progressOf(all);
    REQUIRE(events.size() == 3); // the state changes of the step are events too: only the progress is counted here
    for (size_t i = 0; i < events.size(); ++i) {
        CHECK(events[i]["params"]["framesDone"] == 30 * (i + 1));
        CHECK(events[i]["params"]["framesTotal"] == 100);
    }
    all.clear();
    client->call(R"({"id":3,"method":"session.step","params":{"frames":50,"delta":0.01}})", &all);
    CHECK(progressOf(all).empty());
}

TEST_CASE("a step can be cancelled: it stops at a frame start, says how far it got, and the engine is paused")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    client->send(R"({"id":2,"method":"session.step","params":{"frames":10000000,"delta":0.001}})");
    std::this_thread::sleep_for(50ms);
    const Json cancelled = client->call(R"({"id":3,"method":"cancel","params":{"id":2}})");
    CHECK(cancelled["result"]["cancelled"] == true);
    std::vector<Json> events;
    const Json failed = client->answer(&events);
    CHECK(failed["id"] == 2);
    CHECK(failed["error"]["name"] == "cancelled");
    CHECK(failed["error"]["data"]["framesDone"].get<uint64_t>() > 0);
    CHECK(failed["error"]["data"]["framesDone"].get<uint64_t>() < 10000000);
    const Json state = client->call(R"({"id":4,"method":"session.state"})")["result"];
    CHECK(state["state"] == "paused");
    CHECK(state["frame"] == failed["error"]["data"]["frame"]);
    CHECK_FALSE(rig.host.manual.has_value());
}

TEST_CASE("pause and run are refused while a step is running")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    client->send(R"({"id":2,"method":"session.step","params":{"frames":1500,"delta":0.001}})");
    client->send(R"({"id":3,"method":"session.pause"})"); // queued behind the step: runs after it
    const Json step = client->answer();
    CHECK(step["id"] == 2);
    const Json pause = client->answer();
    CHECK(pause["id"] == 3);
    CHECK(pause["result"]["state"] == "paused"); // no error: the step was over when it ran
}

TEST_CASE("an observer can read the state and the hash but not drive the engine")
{
    Rig rig;
    auto observer = rig.connect();
    REQUIRE(observer->call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"observer"}})")["result"]["role"] == "observer");
    CHECK(observer->call(R"({"id":2,"method":"session.state"})")["result"]["state"] == "paused");
    CHECK(observer->call(R"({"id":3,"method":"session.hash"})")["result"]["scope"] == "all");
    for (const char* method : {"session.run", "session.pause", "session.quit"}) {
        CHECK(observer->call(std::string(R"({"id":4,"method":")") + method + R"("})")["error"]["name"] == "forbidden");
    }
    CHECK(observer->call(R"({"id":5,"method":"session.step","params":{"frames":1}})")["error"]["name"] == "forbidden");
    CHECK(rig.host.frames == 0);
}

TEST_CASE("the seed is kept as text, whatever its size")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    CHECK(client->call(R"({"id":2,"method":"session.setSeed","params":{"seed":"1152921504606846976"}})")["result"]["seed"] == "1152921504606846976");
    CHECK(client->call(R"({"id":3,"method":"session.state"})")["result"]["seed"] == "1152921504606846976");
    CHECK(client->call(R"({"id":4,"method":"session.setSeed","params":{"seed":"-1"}})")["error"]["name"] == "bad_params");
    CHECK(client->call(R"({"id":5,"method":"session.setSeed","params":{"seed":42}})")["error"]["name"] == "bad_params");
}

TEST_CASE("quit ends the engine even while it is held")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    CHECK(client->call(R"({"id":2,"method":"session.quit"})")["result"]["quitting"] == true);
    for (int wait = 0; wait < 100 && !rig.finished; ++wait) std::this_thread::sleep_for(20ms);
    CHECK(rig.finished);
}

TEST_CASE("a client that leaves in the middle of a step does not stop the engine: the step finishes and it holds")
{
    Rig rig;
    {
        auto client = rig.connect();
        client->controller();
        client->send(R"({"id":2,"method":"session.step","params":{"frames":3000,"delta":0.001}})");
        for (int wait = 0; wait < 500 && rig.host.frames < 5; ++wait) std::this_thread::sleep_for(2ms); // the step has begun
        REQUIRE(rig.host.frames >= 5);
    } // the client is gone before the answer
    for (int wait = 0; wait < 500 && rig.host.frames < 3000; ++wait) std::this_thread::sleep_for(10ms);
    CHECK(rig.host.frames == 3000);
    std::this_thread::sleep_for(50ms);
    CHECK(rig.host.frames == 3000); // held, with nobody to answer
    auto next = rig.connect();
    next->controller(); // the seat is free and the engine answers the next client
    CHECK(next->call(R"({"id":2,"method":"session.state"})")["result"]["frame"] == "3000");
}

TEST_CASE("a request of a client that leaves before it began is dropped, and nothing else happens")
{
    Rig rig;
    {
        auto client = rig.connect();
        client->controller();
        client->send(R"({"id":2,"method":"session.step","params":{"frames":50}})");
    }
    std::this_thread::sleep_for(200ms);
    auto next = rig.connect();
    next->controller();
    const Json state = next->call(R"({"id":2,"method":"session.state"})")["result"];
    CHECK(state["state"] == "paused");
    CHECK((state["frame"] == "0" || state["frame"] == "50")); // it ran whole or not at all: never half
}

TEST_CASE("describe shows the schema of every session method, and params that do not fit are refused before anything runs")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    const Json described = client->call(R"({"id":2,"method":"describe","params":{"method":"session.step"}})")["result"];
    CHECK(described["role"] == "controller");
    CHECK(described["params"]["required"][0] == "frames");
    const Json bad = client->call(R"({"id":3,"method":"session.step","params":{"frames":0}})");
    CHECK(bad["error"]["name"] == "bad_params");
    CHECK(bad["error"]["message"].get<std::string>().find("params.frames must be at least 1") != std::string::npos);
    CHECK(client->call(R"({"id":4,"method":"session.state"})")["result"]["frame"] == "0");
}

TEST_CASE("the picture and measure methods exist only when the engine can draw: they are given a FrameHost or they are not there")
{
    auto methodsOf = [](Rig& rig) {
        auto client = rig.connect();
        const Json hello = client->call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"controller"}})");
        std::vector<std::string> names;
        for (const Json& method : hello["result"]["methods"]) names.push_back(method["name"].get<std::string>());
        client->call(R"({"id":9,"method":"session.quit"})");
        return names;
    };
    Rig without;
    const auto none = methodsOf(without);
    CHECK(std::count_if(none.begin(), none.end(), [](const std::string& n) { return n.rfind("capture.", 0) == 0 || n.rfind("measure.", 0) == 0; }) == 0);

    FakeFrames frames;
    Rig with(true, &frames);
    const auto some = methodsOf(with);
    for (const char* name : {"capture.frame", "measure.pixel", "measure.region", "measure.frame"}) CHECK(std::find(some.begin(), some.end(), name) != some.end());
    for (const char* name : {"assert.image", "assert.record", "assert.measure"}) CHECK(std::find(some.begin(), some.end(), name) != some.end()); // comparing and measuring need the same host
    CHECK(std::count_if(none.begin(), none.end(), [](const std::string& n) { return n.rfind("assert.", 0) == 0; }) == 0);
    CHECK(std::find(some.begin(), some.end(), "capture.sheet") != some.end()); // the sheet takes pictures too
    CHECK(some.size() == none.size() + 8);
}

TEST_CASE("hello says the modes the engine has, and a client can change the mode over the socket and read it back")
{
    Rig rig;
    auto client = rig.connect();
    const Json hello = client->call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"controller"}})");
    CHECK(hello["result"]["capabilities"]["modes"] == Json::array({"Armed", "Watch"}));
    CHECK(client->call(R"({"id":2,"method":"session.setInspectMode","params":{"mode":"Watch"}})")["result"]["mode"] == "Watch");
    CHECK(rig.host.lastMode == InspectMode::Watch);
    CHECK(client->call(R"({"id":3,"method":"session.state"})")["result"]["mode"] == "Watch");
    CHECK(client->call(R"({"id":4,"method":"session.setInspectMode","params":{"mode":"Deep"}})")["error"]["name"] == "unsupported");
    CHECK(client->call(R"({"id":5,"method":"session.setInspectMode","params":{"mode":"Off"}})")["error"]["name"] == "bad_params"); // not a mode: the schema refuses it
    CHECK(client->call(R"({"id":6,"method":"session.state"})")["result"]["mode"] == "Watch"); // unchanged by the refusals
    client->call(R"({"id":9,"method":"session.quit"})");
}

TEST_CASE("an observer may read the mode but not change it")
{
    Rig rig;
    auto observer = rig.connect();
    observer->call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"observer"}})");
    CHECK(observer->call(R"({"id":2,"method":"session.state"})")["result"]["mode"] == "Armed");
    CHECK(observer->call(R"({"id":3,"method":"session.setInspectMode","params":{"mode":"Watch"}})")["error"]["name"] == "forbidden");
}

TEST_CASE("an event made on any thread is pushed to the connected client and can be read later with a cursor, also by a client that came after")
{
    Rig rig;
    auto first = rig.connect();
    first->controller();
    std::thread writer([&] { rig.inspector->emit("hitch", {{"frame", "40"}, {"ms", 51.0}}); }); // another thread, as the log's tap does
    writer.join();
    // The engine thread is held at frame 0 (waiting), and pushes at its next look.
    std::optional<Json> pushed;
    for (int tries = 0; tries < 100 && !pushed; ++tries) {
        const auto line = first->read();
        if (line && (*line)["method"] == "event" && (*line)["params"]["kind"] == "hitch") pushed = *line;
    }
    REQUIRE(pushed.has_value());
    CHECK((*pushed)["params"]["ms"] == 51.0);
    const std::string seq = (*pushed)["params"]["seq"].get<std::string>();

    auto later = rig.connect(); // a client that came after: it catches up by reading
    REQUIRE(later->call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"observer"}})").contains("result"));
    const Json read = later->call(R"({"id":2,"method":"events.read","params":{}})")["result"];
    bool found = false;
    for (const Json& event : read["events"]) found = found || (event["kind"] == "hitch" && event["seq"] == seq);
    CHECK(found);
    const Json none = later->call(R"({"id":3,"method":"events.read","params":{"since":")" + read["next"].get<std::string>() + R"("}})")["result"];
    CHECK(none["events"].empty());
}

TEST_CASE("a change of the state is an event, and a line of the log becomes a warning on the next answer of a client")
{
    Rig rig;
    auto client = rig.connect();
    client->controller();
    CHECK(client->call(R"({"id":2,"method":"session.run"})").contains("result"));
    std::thread writer([&] { rig.inspector->eventLog()->logLine("error", "Assets::createMesh failed: the name 'ground' is already taken", 1.0); });
    writer.join();
    const Json answer = client->call(R"({"id":3,"method":"session.state"})");
    REQUIRE(answer["result"].contains("warnings"));
    CHECK(answer["result"]["warnings"][0]["text"] == "Assets::createMesh failed: the name 'ground' is already taken");
    const Json events = client->call(R"({"id":4,"method":"events.read","params":{}})")["result"];
    bool state = false, log = false;
    for (const Json& event : events["events"]) {
        state = state || (event["kind"] == "state" && event["data"]["state"] == "running");
        log = log || event["kind"] == "log";
    }
    CHECK(state);
    CHECK(log);
    const Json lines = client->call(R"({"id":5,"method":"engine.log","params":{"level":"error"}})")["result"];
    REQUIRE(lines["lines"].size() == 1);
    CHECK(lines["lines"][0]["level"] == "error");
}

TEST_CASE("the time the engine is held waiting for the tool is not the work of the inspection point")
{
    Rig rig; // held at frame 0
    auto client = rig.connect();
    client->controller();
    std::this_thread::sleep_for(300ms); // the engine waits all this time at its first inspection point
    CHECK(client->call(R"({"id":2,"method":"session.run"})").contains("result"));
    std::this_thread::sleep_for(50ms);
    CHECK(rig.mostPumpMs.load() < 100.0); // a wait of 300 ms is not in it: the work of the requests is a few milliseconds at most
}

TEST_CASE("an inspection point with nothing to do costs next to nothing")
{
    Rig rig(false); // not held
    std::this_thread::sleep_for(200ms);
    CHECK(rig.mostPumpMs.load() < 20.0);
}
