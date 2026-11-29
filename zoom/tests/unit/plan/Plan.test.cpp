// Tests of the plan: what a step may be, the refusals that say which step is wrong, the limits, and that the example plans of the repository are plans.
#include <doctest/doctest.h>

#include <fstream>
#include "zoom/server/plan/Plan.hpp"
#include "zoom/server/protocol/Schema.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    std::string whyRefused(const Json& plan)
    {
        try {
            static_cast<void>(parsePlan(plan));
        } catch (const std::invalid_argument& error) {
            return error.what();
        }
        return {};
    }

    Json readPlan(const char* name)
    {
        std::ifstream in(std::string(ZOOM_PLANS_DIR) + "/" + name);
        REQUIRE(in.good());
        return Json::parse(in, nullptr, true, true);
    }

} // namespace

TEST_CASE("every kind of step is read into the method it calls, with its params")
{
    const Plan plan = parsePlan(Json::parse(R"({"steps":[{"step":60},{"set":{"entity":3,"patch":{"transform":{}}}},{"camera":"set","params":{"position":[0,1,2],"target":[0,0,0]}},{"capture":"frame"},
        {"measure":"region","params":{"rect":{"x":0,"y":0,"width":4,"height":4}}},{"trace":"topics"},{"analyze":"temporal","params":{"threshold":0.1}},{"assert":"stable","params":{"maxDelta":0.1}},{"world":"get","params":{"name":"A"}},
        {"session":"setClock","params":{"fixedDelta":0.01}}]})"));
    REQUIRE(plan.steps.size() == 10);
    CHECK(plan.stopOnFail);
    const char* methods[] = {"session.step", "world.set", "camera.set", "capture.frame", "measure.region", "trace.topics", "analyze.temporal", "assert.stable", "world.get", "session.setClock"};
    for (size_t i = 0; i < 10; ++i) CHECK(plan.steps[i].method == methods[i]);
    CHECK(plan.steps[0].params == Json({{"frames", 60}}));
    CHECK(plan.steps[3].params == Json::object());
    CHECK(plan.steps[1].label == "set");
}

TEST_CASE("onFail is stop by default, and may be continue")
{
    CHECK(parsePlan(Json::parse(R"({"steps":[{"step":1}],"onFail":"continue"})")).stopOnFail == false);
    CHECK(parsePlan(Json::parse(R"({"steps":[{"step":1}],"onFail":"stop"})")).stopOnFail == true);
    CHECK_FALSE(whyRefused(Json::parse(R"({"steps":[{"step":1}],"onFail":"later"})")).empty());
}

TEST_CASE("a step that is wrong is refused with its number and what to write")
{
    const auto why = [](const char* step) { return whyRefused(Json::parse(std::string(R"({"steps":[{"step":1},)") + step + "]}")); };
    CHECK(why(R"(7)").find("step 1: a step is an object") == 0);
    CHECK(why(R"({"step":0})").find("step 1: step needs a number of frames") == 0);
    CHECK(why(R"({"step":-3})").find("step 1:") == 0);
    CHECK(why(R"({"step":2.5})").find("step 1:") == 0);
    CHECK(why(R"({"jump":1})").find("'jump' is not a step") != std::string::npos);
    CHECK(why(R"({})").find("exactly one thing") != std::string::npos);
    CHECK(why(R"({"step":1,"capture":"frame"})").find("exactly one thing") != std::string::npos);
    CHECK(why(R"({"capture":"video"})").find("not allowed in a plan (use frame)") != std::string::npos);
    CHECK(why(R"({"capture":3})").find("names the method") != std::string::npos);
    CHECK(why(R"({"capture":"frame","params":[]})").find("params must be an object") != std::string::npos);
    CHECK(why(R"({"set":3})").find("params of world.set") != std::string::npos);
    CHECK(why(R"({"step":5,"params":{}})").find("nothing else") != std::string::npos);
}

TEST_CASE("a plan cannot call what ends the engine, lets it run by itself, or runs a plan")
{
    for (const char* method : {"session.quit", "session.run", "session.pause", "plan.run", "scene.load", "world.destroy", "camera.bogus"}) {
        const std::vector<std::string>& allowed = planMethods();
        CHECK(std::find(allowed.begin(), allowed.end(), method) == allowed.end());
    }
    CHECK_FALSE(whyRefused(Json::parse(R"({"steps":[{"session":"quit"}]})")).empty());
    CHECK_FALSE(whyRefused(Json::parse(R"({"steps":[{"plan":"run"}]})")).empty());
}

TEST_CASE("a plan needs steps, at least one and at most the limit")
{
    CHECK_FALSE(whyRefused(Json::object()).empty());
    CHECK_FALSE(whyRefused(Json::parse(R"({"steps":[]})")).empty());
    CHECK_FALSE(whyRefused(Json::parse(R"({"steps":"go"})")).empty());
    Json steps = Json::array();
    const Json oneFrame = Json::parse(R"({"step":1})");
    for (size_t i = 0; i < maxPlanSteps; ++i) steps.push_back(oneFrame);
    Json plan = Json::object();
    plan["steps"] = steps;
    CHECK(whyRefused(plan).empty());
    plan["steps"].push_back(oneFrame);
    CHECK(whyRefused(plan).find("at most") != std::string::npos);
}

TEST_CASE("the schema of a plan is a valid schema, and refuses what is not a plan before the plan is read")
{
    CHECK(checkSchema(planSchema()).empty());
    CHECK(checkValue(planSchema(), Json::parse(R"({"steps":[{"step":1}]})")).empty());
    CHECK_FALSE(checkValue(planSchema(), Json::parse(R"({"steps":[]})")).empty());
    CHECK_FALSE(checkValue(planSchema(), Json::parse(R"({"steps":[{"step":1}],"extra":1})")).empty());
    CHECK_FALSE(checkValue(planSchema(), Json::parse(R"({"steps":[1]})")).empty());
}

TEST_CASE("the plans in the repository are plans, and say what they are for")
{
    for (const char* name : {"camera-path.json", "lights-stability.json"}) {
        INFO("plan " << name);
        Json file = readPlan(name);
        REQUIRE(file.contains("about"));
        CHECK(checkValue(planSchema(), file).empty());
        CHECK(whyRefused(file).empty());
    }
}
