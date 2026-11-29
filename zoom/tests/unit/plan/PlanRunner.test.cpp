// Tests of the plan runner with a small fake engine: the steps run in order with their results and indexes, a failing step stops the plan or is told and the plan goes on, the frames of a step go through the session, a plan can be
// cancelled between steps and inside a step and leaves the engine paused, the pictures of all the steps travel in one list, and a second plan or a plan on an engine that is not paused is refused.
#include <doctest/doctest.h>

#include "zoom/server/plan/PlanRunner.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/session/SessionMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeEngine final : SessionHost {
        uint64_t frames{0};
        uint64_t frame() const override { return frames; }
        double time() const override { return static_cast<double>(frames) / 60.0; }
        double deltaTime() const override { return 1.0 / 60.0; }
        void setManualDelta(std::optional<double>) override {}
        void requestQuit() override {}
        bool quitRequested() const override { return false; }
        void keepAlive() override {}
        uint64_t hash(HashScope) const override { return frames; }
    };

    struct Rig {
        FakeEngine engine;
        Session session;
        MethodTable table;
        std::unique_ptr<PlanRunner> runner;
        std::vector<std::pair<uint64_t, HandlerResult>> answers;
        std::vector<std::pair<uint64_t, Error>> failures;
        std::vector<Json> progress;
        std::vector<std::string> called;

        void add(const char* name, Handler handler, Role role = Role::Controller)
        {
            table.addCore(makeMethod(name, "A method for the tests.", role, Json::parse(R"({"type":"object"})"), Json::parse(R"({"type":"object"})"), Json::array({{{"params", Json::object()}, {"result", Json::object()}}}), {}, std::move(handler)));
        }

        Rig()
        {
            registerSessionMethods(table, session, engine);
            add("world.set", [this](const Request&, CallContext&) { called.push_back("world.set"); return HandlerResult{{{"entity", 1}}, {}, false}; });
            add("assert.stable", [this](const Request& request, CallContext&) -> HandlerResult {
                called.push_back("assert.stable");
                if (request.params.value("fails", false)) throw MethodError(ErrorCode::AssertionFailed, "the region changed", {{"maxChange", 0.5}});
                return HandlerResult{{{"stable", true}}, {}, false};
            });
            add("capture.frame", [this](const Request&, CallContext&) {
                called.push_back("capture.frame");
                HandlerResult result;
                result.result = {{"image", {{"blob", 0}}}, {"width", 4}};
                result.blobs.push_back({"image/png", {1, 2, 3}});
                return result;
            });
            table.freeze();
            runner = std::make_unique<PlanRunner>(table, session, engine, PlanRunner::Hooks{[this](uint64_t owner, const HandlerResult& result) { answers.emplace_back(owner, result); },
                                                                                            [this](uint64_t owner, const Error& error) { failures.emplace_back(owner, error); },
                                                                                            [this](const std::string& kind, Json data) { if (kind == "progress") progress.push_back(std::move(data)); }});
            session.pause();
        }

        // What the inspector does at each look: the plan's steps that need no frames, then the session's tick; and a frame runs when the tick says so.
        void run(size_t looks = 1000)
        {
            for (size_t i = 0; i < looks && runner->running(); ++i) {
                runner->advance();
                if (!runner->running()) break;
                const Session::Tick tick = session.atFrameStart(engine.frames);
                switch (tick.kind) {
                    case Session::Tick::Kind::Proceed: ++engine.frames; break;
                    case Session::Tick::Kind::StepFinished: if (tick.owner == PlanRunner::stepOwner) runner->stepEnded(true, tick.framesDone); break;
                    case Session::Tick::Kind::StepCancelled: if (tick.owner == PlanRunner::stepOwner) runner->stepEnded(false, tick.framesDone); break;
                    case Session::Tick::Kind::Hold: break;
                }
            }
        }

        void start(const char* plan, uint64_t owner = 7, std::shared_ptr<const std::atomic<bool>> cancelled = nullptr) { runner->start(parsePlan(Json::parse(plan)), owner, std::move(cancelled)); }
    };

} // namespace

TEST_CASE("the steps run in order, each with its index and result, and the answer is one result for the connection that asked")
{
    Rig rig;
    rig.start(R"({"steps":[{"set":{"entity":1,"patch":{}}},{"step":3},{"assert":"stable"}]})");
    rig.run();
    REQUIRE(rig.answers.size() == 1);
    CHECK(rig.answers[0].first == 7);
    const Json& result = rig.answers[0].second.result;
    CHECK(result["ok"] == true);
    CHECK(result["stepsRun"] == 3);
    REQUIRE(result["results"].size() == 3);
    for (size_t i = 0; i < 3; ++i) CHECK(result["results"][i]["index"] == i);
    CHECK(result["results"][1]["step"] == "step");
    CHECK(result["results"][1]["result"]["frames"] == 3);
    CHECK(result["results"][1]["result"]["frame"] == "3");
    CHECK(result["frame"] == "3");
    CHECK(rig.called == std::vector<std::string>{"world.set", "assert.stable"});
    CHECK(rig.session.mode() == RunMode::Paused); // paused again, as after a step
    CHECK_FALSE(rig.runner->running());
}

TEST_CASE("a failing assertion stops the plan there and says which step, and the steps after it do not run")
{
    Rig rig;
    rig.start(R"({"steps":[{"step":1},{"assert":"stable","params":{"fails":true}},{"set":{"entity":1,"patch":{}}}]})");
    rig.run();
    REQUIRE(rig.answers.size() == 1);
    const Json& result = rig.answers[0].second.result;
    CHECK(result["ok"] == false);
    CHECK(result["failedAt"] == 1);
    CHECK(result["stepsRun"] == 2);
    CHECK(result["stepsTotal"] == 3);
    CHECK(result["results"][1]["error"]["code"] == "assertion_failed");
    CHECK(result["results"][1]["error"]["data"]["maxChange"] == 0.5);
    CHECK(rig.called == std::vector<std::string>{"assert.stable"});
}

TEST_CASE("with onFail continue a failing step is told and the plan goes on, and the first failure is the one named")
{
    Rig rig;
    rig.start(R"({"onFail":"continue","steps":[{"assert":"stable","params":{"fails":true}},{"set":{"entity":1,"patch":{}}},{"assert":"stable","params":{"fails":true}}]})");
    rig.run();
    const Json& result = rig.answers.at(0).second.result;
    CHECK(result["ok"] == false);
    CHECK(result["failedAt"] == 0);
    CHECK(result["stepsRun"] == 3);
    CHECK(result["results"][1]["ok"] == true);
}

TEST_CASE("a step the engine has no method for fails as unsupported, and params that do not fit the method's schema fail as bad_params, without running it")
{
    Rig rig;
    rig.start(R"({"onFail":"continue","steps":[{"camera":"get"},{"session":"setClock","params":{"fixedDelta":"fast"}},{"set":{"entity":1,"patch":{}}}]})");
    rig.run();
    const Json& results = rig.answers.at(0).second.result["results"];
    CHECK(results[0]["error"]["code"] == "unsupported"); // this engine has no camera methods
    CHECK(results[0]["error"]["message"].get<std::string>().find("camera.get") != std::string::npos);
    CHECK(results[1]["error"]["code"] == "bad_params");
    CHECK(results[1]["error"]["data"]["issues"].size() >= 1);
    CHECK(results[2]["ok"] == true); // and the plan went on
    CHECK(rig.session.fixedDelta() == std::nullopt); // the clock was not set by the step that did not fit
}

TEST_CASE("the pictures of all the steps come in one list, and each step's result points to its own")
{
    Rig rig;
    rig.start(R"({"steps":[{"capture":"frame"},{"capture":"frame"},{"capture":"frame"}]})");
    rig.run();
    const HandlerResult& answer = rig.answers.at(0).second;
    CHECK(answer.blobs.size() == 3);
    for (size_t i = 0; i < 3; ++i) CHECK(answer.result["results"][i]["result"]["image"]["blob"] == i);
}

TEST_CASE("pictures that together are more than the limit fail the step that would go over it, and the answer still comes")
{
    Rig rig;
    rig.runner = std::make_unique<PlanRunner>(rig.table, rig.session, rig.engine,
                                              PlanRunner::Hooks{[&](uint64_t owner, const HandlerResult& result) { rig.answers.emplace_back(owner, result); }, [&](uint64_t, const Error&) {}, [](const std::string&, Json) {}}, 7); // 7 bytes: two pictures of 3
    rig.start(R"({"onFail":"continue","steps":[{"capture":"frame"},{"capture":"frame"},{"capture":"frame"}]})");
    rig.run();
    const HandlerResult& answer = rig.answers.at(0).second;
    CHECK(answer.blobs.size() == 2);
    CHECK(answer.result["results"][2]["error"]["code"] == "too_large");
    CHECK(answer.result["results"][2]["error"]["data"]["limit"] == 7);
    CHECK(answer.result["results"][1]["ok"] == true);
}

TEST_CASE("progress is told after every step, with how many are done of how many")
{
    Rig rig;
    rig.start(R"({"steps":[{"set":{"entity":1,"patch":{}}},{"step":2},{"set":{"entity":1,"patch":{}}}]})");
    rig.run();
    REQUIRE(rig.progress.size() == 3);
    CHECK(rig.progress[0]["stepsDone"] == 1);
    CHECK(rig.progress[2]["stepsDone"] == 3);
    CHECK(rig.progress[2]["stepsTotal"] == 3);
}

TEST_CASE("a plan is refused when another is running and when the engine is not paused")
{
    Rig rig;
    rig.start(R"({"steps":[{"step":5}]})");
    try {
        rig.start(R"({"steps":[{"step":1}]})", 8);
        FAIL("a second plan should be refused");
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::Busy);
    }
    rig.run();
    Rig running;
    running.session.run();
    try {
        running.start(R"({"steps":[{"step":1}]})");
        FAIL("a plan on an engine that runs should be refused");
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::NotPaused);
    }
}

TEST_CASE("a plan that is cancelled between steps stops there, answers cancelled with what it did, and the engine is paused")
{
    Rig rig;
    auto flag = std::make_shared<std::atomic<bool>>(false);
    rig.start(R"({"steps":[{"set":{"entity":1,"patch":{}}},{"set":{"entity":1,"patch":{}}}]})", 7, flag);
    flag->store(true);
    rig.run();
    CHECK(rig.answers.empty());
    REQUIRE(rig.failures.size() == 1);
    CHECK(rig.failures[0].first == 7);
    CHECK(rig.failures[0].second.code == ErrorCode::Cancelled);
    CHECK(rig.failures[0].second.data["state"] == "paused");
    CHECK(rig.called.empty()); // the flag was up before the first step
    CHECK_FALSE(rig.runner->running());
}

TEST_CASE("a plan that is cancelled in the middle of a step of frames stops after the frames that ran and leaves the engine paused")
{
    Rig rig;
    auto flag = std::make_shared<std::atomic<bool>>(false);
    rig.start(R"({"steps":[{"set":{"entity":1,"patch":{}}},{"step":1000},{"set":{"entity":1,"patch":{}}}]})", 7, flag);
    rig.run(50); // some frames run
    CHECK(rig.runner->running());
    flag->store(true);
    rig.run();
    REQUIRE(rig.failures.size() == 1);
    CHECK(rig.failures[0].second.code == ErrorCode::Cancelled);
    CHECK(rig.failures[0].second.data["stepsRun"] == 1); // only the first step finished
    CHECK(rig.failures[0].second.data["state"] == "paused");
    CHECK(rig.session.mode() == RunMode::Paused);
    CHECK(rig.called == std::vector<std::string>{"world.set"}); // the step after the cancelled one never ran
}

TEST_CASE("the same plan run twice from the same start gives the same answer")
{
    const char* plan = R"({"steps":[{"step":10},{"assert":"stable"},{"capture":"frame"},{"step":5},{"set":{"entity":1,"patch":{}}}]})";
    Json first;
    Json second;
    for (Json* answer : {&first, &second}) {
        Rig rig;
        rig.start(plan);
        rig.run();
        *answer = rig.answers.at(0).second.result;
    }
    CHECK(first == second);
}

TEST_CASE("a native step runs the engine's own work and tells its result, and one that throws fails like any step")
{
    Rig rig;
    Plan plan;
    plan.steps.push_back({"", Json::object(), "work", [] { return Json{{"done", true}}; }});
    plan.steps.push_back({"", Json::object(), "refused", []() -> Json { throw MethodError(ErrorCode::TooLarge, "too big"); }});
    plan.steps.push_back({"", Json::object(), "broken", []() -> Json { throw std::runtime_error("boom"); }});
    plan.stopOnFail = false;
    rig.runner->start(std::move(plan), 7, nullptr);
    rig.run();
    const Json& results = rig.answers.at(0).second.result["results"];
    CHECK(results[0]["result"]["done"] == true);
    CHECK(results[1]["error"]["code"] == "too_large");
    CHECK(results[2]["error"]["code"] == "internal");
    CHECK(rig.answers[0].second.result["failedAt"] == 1);
}

TEST_CASE("a finisher makes the answer from the plan's own, and one that throws is told as an internal error and does not escape")
{
    Rig rig;
    Plan plan;
    plan.steps.push_back({"", Json::object(), "work", [] { return Json{{"done", true}}; }});
    bool seenOk = false;
    rig.runner->start(plan, 7, nullptr, [&](const Json& answer, std::vector<Blob>&, uint64_t owner, const PlanRunner::Hooks& hooks) {
        seenOk = answer["ok"].get<bool>();
        hooks.finish(owner, HandlerResult{{{"mine", 1}}, {}, false});
    });
    rig.run();
    CHECK(seenOk);
    REQUIRE(rig.answers.size() == 1);
    CHECK(rig.answers[0].second.result == Json({{"mine", 1}}));

    rig.runner->start(plan, 8, nullptr, [](const Json&, std::vector<Blob>&, uint64_t, const PlanRunner::Hooks&) { throw std::runtime_error("cannot compose"); });
    CHECK_NOTHROW(rig.run());
    REQUIRE(rig.failures.size() == 1);
    CHECK(rig.failures[0].second.code == ErrorCode::Internal);
    CHECK(rig.failures[0].second.message.find("cannot compose") != std::string::npos);
    CHECK_FALSE(rig.runner->running());
}
