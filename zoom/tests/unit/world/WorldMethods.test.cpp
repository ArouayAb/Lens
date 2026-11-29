// Tests of the world methods against a small fake engine: who may call what, the refusals with the right code, the `edit` events (only for what was done), and the examples that the table checks against its schemas.
#include <doctest/doctest.h>

#include "zoom/server/protocol/Schema.hpp"
#include "zoom/server/world/WorldMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    // Answers with the smallest result that fits each schema, and refuses what it is told to.
    struct FakeWorld final : WorldHost {
        std::vector<std::string> calls;
        std::optional<WorldFault> refuse;

        void maybeRefuse() const
        {
            if (refuse) throw *refuse;
        }
        Json list(const Json&) const override { maybeRefuse(); return {{"total", 0}, {"offset", 0}, {"entities", Json::array()}}; }
        Json get(const Json&) const override { maybeRefuse(); return {{"entity", 0}, {"entry", Json::object()}, {"unnamed", Json::array()}}; }
        Json query(const Json&) const override { maybeRefuse(); return {{"hits", Json::array()}, {"truncated", false}}; }
        Json bounds(uint32_t entity) const override { maybeRefuse(); return {{"entity", entity}, {"min", {0, 0, 0}}, {"max", {1, 1, 1}}}; }
        Json assetsList(const std::string& kind) const override { maybeRefuse(); return {{"kind", kind}, {"names", Json::array()}}; }
        Json assetsStats() const override { maybeRefuse(); return {{"counts", Json::object()}}; }
        Json set(uint32_t entity, const Json&) override { maybeRefuse(); calls.push_back("set"); return {{"entity", entity}}; }
        Json spawn(const Json&) override { maybeRefuse(); calls.push_back("spawn"); return {{"entity", 4}}; }
        Json destroy(uint32_t entity) override { maybeRefuse(); calls.push_back("destroy"); return {{"entity", entity}}; }
        Json sceneLoad(const std::string&) override { maybeRefuse(); calls.push_back("load"); return {{"entities", 2}}; }
        Json sceneSave(const std::string&) override { maybeRefuse(); calls.push_back("save"); return {{"entities", 2}}; }
        Json cameraGet() const override { return {{"source", "scene"}}; }
        Json cameraSet(const Json&) override { maybeRefuse(); calls.push_back("camera.set"); return {{"source", "session"}}; }
        Json cameraFollow(const Json&) override { maybeRefuse(); calls.push_back("camera.follow"); return {{"source", "session"}}; }
        Json cameraClear() override { calls.push_back("camera.clear"); return {{"source", "scene"}}; }
        Json cameraRay(const Json&) const override { maybeRefuse(); return {{"origin", {0, 0, 0}}, {"direction", {0, 0, -1}}}; }
        void atFrameStart() override {}
    };

    struct Fixture {
        FakeWorld world;
        MethodTable table;
        std::vector<std::pair<std::string, Json>> events;
        Fixture() { registerWorldMethods(table, world, [this](const std::string& kind, Json data) { events.emplace_back(kind, std::move(data)); }); }

        HandlerResult call(const std::string& name, const Json& params = Json::object())
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            return table.find(name)->handler(request, context);
        }
        ErrorCode refusal(const std::string& name, const Json& params = Json::object())
        {
            try {
                static_cast<void>(call(name, params));
            } catch (const MethodError& error) {
                return error.error().code;
            }
            return ErrorCode::Internal;
        }
    };

} // namespace

TEST_CASE("the world methods are registered, only the edits and the camera's changes are for the controller, and the examples fit their schemas")
{
    Fixture f;
    for (const char* name : {"world.list", "world.get", "world.query", "world.bounds", "assets.list", "assets.stats", "camera.get", "camera.ray"}) {
        REQUIRE(f.table.find(name) != nullptr);
        CHECK(f.table.find(name)->info.role == Role::Observer);
    }
    for (const char* name : {"world.set", "world.spawn", "world.destroy", "scene.load", "scene.save", "camera.set", "camera.follow", "camera.clear"}) {
        REQUIRE(f.table.find(name) != nullptr);
        CHECK(f.table.find(name)->info.role == Role::Controller);
    }
    CHECK(f.table.list().size() == 16);
    const auto failures = checkExamples(f.table);
    for (const std::string& failure : failures) MESSAGE(failure);
    CHECK(failures.empty());
}

TEST_CASE("an edit that was made is told as an edit event with what it was, and one that was refused is not")
{
    Fixture f;
    static_cast<void>(f.call("world.set", {{"entity", 3}, {"patch", {{"transform", {{"position", {1, 2, 3}}}}}}}));
    static_cast<void>(f.call("world.spawn", {{"entry", {{"name", "Lamp"}}}}));
    static_cast<void>(f.call("world.destroy", {{"entity", 3}}));
    static_cast<void>(f.call("scene.load", {{"path", "a.json"}}));
    REQUIRE(f.events.size() == 4);
    CHECK(f.events[0].first == "edit");
    CHECK(f.events[0].second["method"] == "world.set");
    CHECK(f.events[0].second["entity"] == 3);
    CHECK(f.events[1].second["entity"] == 4); // the entity that the spawn made
    CHECK(f.events[3].second["path"] == "a.json");

    f.events.clear();
    f.world.refuse = WorldFault(WorldFault::Kind::BadEntity, "no such entity");
    CHECK(f.refusal("world.set", {{"entity", 9}, {"patch", Json::object()}}) == ErrorCode::BadEntity);
    CHECK(f.refusal("world.destroy", {{"entity", 9}}) == ErrorCode::BadEntity);
    CHECK(f.events.empty());
    CHECK(f.world.calls.size() == 4); // nothing more was done
}

TEST_CASE("a host's refusal is the error of the call with its code, and a bad patch is bad_params")
{
    Fixture f;
    f.world.refuse = WorldFault(WorldFault::Kind::BadParams, "the patch is wrong");
    CHECK(f.refusal("world.set", {{"entity", 1}, {"patch", {{"x", 1}}}}) == ErrorCode::BadParams);
    CHECK(f.refusal("world.query", {{"name", "a"}}) == ErrorCode::BadParams);
    f.world.refuse = WorldFault(WorldFault::Kind::Unsupported, "no renderer");
    CHECK(f.refusal("camera.ray", {{"x", 1}, {"y", 1}}) == ErrorCode::Unsupported);
}

TEST_CASE("camera changes are told as edit events too, and a camera that is cleared says so")
{
    Fixture f;
    static_cast<void>(f.call("camera.set", {{"position", {0, 5, 5}}, {"target", {0, 0, 0}}}));
    static_cast<void>(f.call("camera.clear"));
    REQUIRE(f.events.size() == 2);
    CHECK(f.events[0].second["method"] == "camera.set");
    CHECK(f.events[1].second["method"] == "camera.clear");
}

TEST_CASE("the schemas hold the limits of the inputs: a page, a path of the camera, a path of a file, and the name of a part")
{
    Fixture f;
    const Json list = f.table.find("world.list")->info.paramsSchema;
    CHECK(Zoom::checkValue(list, {{"limit", 501}}).size() == 1);
    CHECK(Zoom::checkValue(list, {{"limit", 500}}).empty());
    CHECK(Zoom::checkValue(list, {{"bogus", 1}}).size() == 1);
    const Json follow = f.table.find("camera.follow")->info.paramsSchema;
    const Json view = {{"position", {0, 1, 2}}, {"target", {0, 0, 0}}};
    CHECK(Zoom::checkValue(follow, {{"points", {view}}, {"framesPerSegment", 10}}).size() >= 1); // one point is no path
    CHECK(Zoom::checkValue(follow, {{"points", {view, view}}, {"framesPerSegment", 10}}).empty());
    Json many = Json::array();
    for (int i = 0; i < 257; ++i) many.push_back(view);
    CHECK_FALSE(Zoom::checkValue(follow, {{"points", many}, {"framesPerSegment", 10}}).empty());
    CHECK_FALSE(Zoom::checkValue(follow, {{"points", {view, view}}, {"framesPerSegment", 0}}).empty());
    const Json load = f.table.find("scene.load")->info.paramsSchema;
    CHECK(Zoom::checkValue(load, {{"path", std::string(257, 'a')}}).size() == 1);
    CHECK(Zoom::checkValue(load, {{"path", ""}}).size() == 1);
    const Json vec = f.table.find("camera.set")->info.paramsSchema;
    CHECK_FALSE(Zoom::checkValue(vec, {{"position", {0, 1}}, {"target", {0, 0, 0}}}).empty()); // a point has three numbers
    CHECK_FALSE(Zoom::checkValue(vec, {{"position", {0, 1, "x"}}, {"target", {0, 0, 0}}}).empty());
}
