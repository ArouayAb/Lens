// Tests of the session methods without a socket: each is registered with a schema and an example (the contract test runs them all), and each does what it says to the session and the host, and refuses what it must.
#include <doctest/doctest.h>

#include "zoom/server/session/SessionMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeHost final : SessionHost {
        uint64_t frameNumber{7};
        double seconds{0.5};
        std::optional<double> manual;
        bool quit{false};
        uint64_t frame() const override { return frameNumber; }
        double time() const override { return seconds; }
        double deltaTime() const override { return 0.25; }
        void setManualDelta(std::optional<double> delta) override { manual = delta; }
        void requestQuit() override { quit = true; }
        bool quitRequested() const override { return quit; }
        void keepAlive() override {}
        uint64_t hash(HashScope scope) const override { return 0xabcdef0000000000ull + static_cast<uint64_t>(scope); }
        std::vector<InspectMode> modes{InspectMode::Armed, InspectMode::Watch};
        std::vector<InspectMode> changes; // what modeChanged was told
        std::vector<InspectMode> supportedModes() const override { return modes; }
        void modeChanged(InspectMode mode) override { changes.push_back(mode); }
    };

    struct Fixture {
        Session session;
        FakeHost host;
        MethodTable table;
        std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);

        Fixture() { registerSessionMethods(table, session, host); }

        HandlerResult call(const std::string& name, const Json& params = Json::object(), Role role = Role::Controller)
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            context.role = role;
            context.connection = 5;
            context.cancelled = cancelled;
            return table.find(name)->handler(request, context);
        }

        ErrorCode refusal(const std::string& name, const Json& params = Json::object())
        {
            try {
                static_cast<void>(call(name, params));
            } catch (const MethodError& error) {
                return error.error().code;
            }
            return ErrorCode::Internal; // not reached by a test that expects a refusal
        }
    };

} // namespace

TEST_CASE("all nine session methods are registered, each with a summary, a schema and an example that the handler really satisfies")
{
    Fixture f;
    const auto all = f.table.list();
    REQUIRE(all.size() == 9);
    for (const char* name : {"session.state", "session.pause", "session.run", "session.quit", "session.step", "session.setSeed", "session.setClock", "session.setInspectMode", "session.hash"}) CHECK(f.table.find(name) != nullptr);
    // The step answers later, so its example cannot be run here; the others are run against their result schemas.
    const auto failures = checkExamples(f.table, [](const Method& method) { return method.info.name == "session.step"; });
    CHECK(failures == std::vector<std::string>{});
}

TEST_CASE("state reports the mode, the frame and time as the host says, the seed as text, and the clock")
{
    Fixture f;
    const Json state = f.call("session.state").result;
    CHECK(state["state"] == "running");
    CHECK(state["frame"] == "7");
    CHECK(state["time"] == 0.5);
    CHECK(state["delta"] == 0.25);
    CHECK(state["seed"] == "0");
    CHECK(state["fixedClock"] == false);
    CHECK(state["fixedDelta"].is_null());
    CHECK(state["mode"] == "Armed");
}

TEST_CASE("pause and run change the mode, and are refused with busy while a step is running")
{
    Fixture f;
    CHECK(f.call("session.pause").result["state"] == "paused");
    CHECK(f.call("session.run").result["state"] == "running");
    f.call("session.pause");
    REQUIRE(f.call("session.step", {{"frames", 3}}).deferred);
    CHECK(f.refusal("session.pause") == ErrorCode::Busy);
    CHECK(f.refusal("session.run") == ErrorCode::Busy);
    CHECK(f.refusal("session.setClock", {{"real", true}}) == ErrorCode::Busy);
}

TEST_CASE("a step needs a paused engine, is deferred, sets the exact clock, and starts the session's step")
{
    Fixture f;
    CHECK(f.refusal("session.step", {{"frames", 3}}) == ErrorCode::NotPaused); // it is running
    f.call("session.pause");
    const HandlerResult result = f.call("session.step", {{"frames", 3}, {"delta", 0.1}});
    CHECK(result.deferred);
    CHECK(f.session.mode() == RunMode::Stepping);
    CHECK(f.host.manual.value() == 0.1);
    CHECK(f.session.atFrameStart(7).kind == Session::Tick::Kind::Proceed); // the frames run (the host is at frame 7)
    CHECK(f.session.atFrameStart(10).kind == Session::Tick::Kind::StepFinished);
}

TEST_CASE("a step without a delta uses the clock of the session, or 1/60 s")
{
    Fixture f;
    f.call("session.pause");
    f.call("session.step", {{"frames", 1}});
    CHECK(f.host.manual.value() == doctest::Approx(1.0 / 60.0));
    Fixture g;
    g.call("session.setClock", {{"fixedDelta", 0.04}});
    g.call("session.pause");
    g.call("session.step", {{"frames", 1}});
    CHECK(g.host.manual.value() == 0.04);
}

TEST_CASE("the clock is fixed with a delta or made real, one of the two")
{
    Fixture f;
    const Json fixed = f.call("session.setClock", {{"fixedDelta", 0.02}}).result;
    CHECK(fixed["fixedClock"] == true);
    CHECK(f.host.manual.value() == 0.02);
    CHECK(f.call("session.setClock", {{"real", true}}).result["fixedClock"] == false);
    CHECK_FALSE(f.host.manual.has_value());
    CHECK(f.refusal("session.setClock") == ErrorCode::BadParams);
    CHECK(f.refusal("session.setClock", {{"real", true}, {"fixedDelta", 0.1}}) == ErrorCode::BadParams);
    CHECK(f.refusal("session.setClock", {{"real", false}}) == ErrorCode::BadParams);
}

TEST_CASE("the seed is read as text and kept whole")
{
    Fixture f;
    CHECK(f.call("session.setSeed", {{"seed", "18446744073709551615"}}).result["seed"] == "18446744073709551615");
    CHECK(f.session.seed() == 18446744073709551615ull);
    CHECK(f.refusal("session.setSeed", {{"seed", "18446744073709551616"}}) == ErrorCode::BadParams);
}

TEST_CASE("hash asks the host for the scope, in sixteen digits, with the frame as text")
{
    Fixture f;
    const Json all = f.call("session.hash", Json::object(), Role::Observer).result;
    CHECK(all["scope"] == "all");
    CHECK(all["hash"] == "abcdef0000000002");
    CHECK(all["frame"] == "7");
    CHECK(f.call("session.hash", {{"scope", "world"}}).result["hash"] == "abcdef0000000000");
    CHECK(f.call("session.hash", {{"scope", "physics"}}).result["hash"] == "abcdef0000000001");
}

TEST_CASE("quit asks the host to quit")
{
    Fixture f;
    CHECK(f.call("session.quit").result["quitting"] == true);
    CHECK(f.host.quit);
}

TEST_CASE("only state and hash may be called by an observer: the rest need the controller")
{
    Fixture f;
    for (const Method* method : f.table.list()) {
        const bool reads = method->info.name == "session.state" || method->info.name == "session.hash";
        CHECK_MESSAGE((method->info.role == Role::Observer) == reads, method->info.name);
    }
}

TEST_CASE("the inspect mode is chosen with session.setInspectMode, reported by session.state, and the host is told once for each change")
{
    Fixture f;
    CHECK(f.call("session.state").result["mode"] == "Armed");
    const HandlerResult chosen = f.call("session.setInspectMode", {{"mode", "Watch"}});
    CHECK(chosen.result["mode"] == "Watch");
    CHECK(chosen.result["supported"] == Json::array({"Armed", "Watch"}));
    CHECK(f.call("session.state").result["mode"] == "Watch");
    CHECK(f.session.inspectMode() == InspectMode::Watch);
    CHECK(f.host.changes == std::vector<InspectMode>{InspectMode::Watch});
    static_cast<void>(f.call("session.setInspectMode", {{"mode", "Watch"}})); // the mode it is in: nothing changes, nobody is told
    CHECK(f.host.changes.size() == 1);
    static_cast<void>(f.call("session.setInspectMode", {{"mode", "Armed"}}));
    CHECK(f.host.changes == std::vector<InspectMode>{InspectMode::Watch, InspectMode::Armed});
}

TEST_CASE("a mode the engine does not have is refused with the ones it has, and nothing changes")
{
    Fixture f;
    const ErrorCode code = f.refusal("session.setInspectMode", {{"mode", "Deep"}});
    CHECK(code == ErrorCode::Unsupported);
    try {
        static_cast<void>(f.call("session.setInspectMode", {{"mode", "Deep"}}));
    } catch (const MethodError& error) {
        CHECK(error.error().data["supported"] == Json::array({"Armed", "Watch"}));
        CHECK(std::string(error.what()).find("does not have the Deep mode") != std::string::npos);
    }
    CHECK(f.session.inspectMode() == InspectMode::Armed);
    CHECK(f.host.changes.empty());
    f.host.modes = {InspectMode::Armed}; // an engine with only the cheapest
    CHECK(f.refusal("session.setInspectMode", {{"mode", "Watch"}}) == ErrorCode::Unsupported);
}

TEST_CASE("the schema of session.setInspectMode lists every mode, and a name that is not one is not in it")
{
    Fixture f;
    const Json& schema = f.table.find("session.setInspectMode")->info.paramsSchema;
    CHECK(schema["properties"]["mode"]["enum"] == Json::array({"Armed", "Watch", "Deep"}));
    CHECK(schema["required"] == Json::array({"mode"}));
    CHECK(f.table.find("session.setInspectMode")->info.role == Role::Controller); // it changes what the engine does
}
