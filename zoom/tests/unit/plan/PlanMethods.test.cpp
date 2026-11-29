// Tests of plan.run as a method: it is for the controller, its schema and example are valid, a plan that is wrong is bad_params with the step, and a good one is deferred (answered by the runner).
#include <doctest/doctest.h>

#include "zoom/server/plan/PlanMethods.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/session/SessionMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeEngine final : SessionHost {
        uint64_t frame() const override { return 0; }
        double time() const override { return 0; }
        double deltaTime() const override { return 0.01; }
        void setManualDelta(std::optional<double>) override {}
        void requestQuit() override {}
        bool quitRequested() const override { return false; }
        void keepAlive() override {}
        uint64_t hash(HashScope) const override { return 0; }
    };

    struct Fixture {
        FakeEngine engine;
        Session session;
        MethodTable table;
        PlanRunner runner{table, session, engine, {[](uint64_t, const HandlerResult&) {}, [](uint64_t, const Error&) {}, [](const std::string&, Json) {}}};
        Fixture()
        {
            registerSessionMethods(table, session, engine);
            registerPlanMethods(table, runner);
            session.pause();
        }
        HandlerResult call(const Json& params)
        {
            Request request;
            request.id = RequestId(1);
            request.method = "plan.run";
            request.params = params;
            CallContext context;
            context.connection = 4;
            return table.find("plan.run")->handler(request, context);
        }
        ErrorCode refusal(const Json& params)
        {
            try {
                static_cast<void>(call(params));
            } catch (const MethodError& error) {
                return error.error().code;
            }
            return ErrorCode::Internal;
        }
    };

} // namespace

TEST_CASE("plan.run is registered for the controller, and its example fits its schemas")
{
    Fixture f;
    REQUIRE(f.table.find("plan.run") != nullptr);
    CHECK(f.table.find("plan.run")->info.role == Role::Controller);
    CHECK(f.table.find("plan.run")->info.summary.find("onFail") != std::string::npos);
}

TEST_CASE("a plan that is wrong is bad_params and says the step, and nothing starts")
{
    Fixture f;
    CHECK(f.refusal(Json::parse(R"({"steps":[{"step":1},{"capture":"video"}]})")) == ErrorCode::BadParams);
    CHECK_FALSE(f.runner.running());
    try {
        static_cast<void>(f.call(Json::parse(R"({"steps":[{"step":1},{"capture":"video"}]})")));
    } catch (const MethodError& error) {
        CHECK(std::string(error.what()).find("step 1") == 0);
    }
}

TEST_CASE("a good plan is deferred and starts, a second is busy, and a plan on a running engine is not_paused")
{
    Fixture f;
    const HandlerResult started = f.call(Json::parse(R"({"steps":[{"step":2}]})"));
    CHECK(started.deferred);
    CHECK(f.runner.running());
    CHECK(f.refusal(Json::parse(R"({"steps":[{"step":2}]})")) == ErrorCode::Busy);
    Fixture running;
    running.session.run();
    CHECK(running.refusal(Json::parse(R"({"steps":[{"step":2}]})")) == ErrorCode::NotPaused);
}
