// Tests of the trace methods without a socket: each is registered with a schema and an example (the contract test runs them), reads what the host says, and refuses what it must.
#include <doctest/doctest.h>

#include <algorithm>
#include "zoom/server/protocol/Schema.hpp"
#include "zoom/server/trace/TraceMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeTrace final : TraceHost {
        std::vector<TraceTopic> list{{"lights.kept", "record", "lighting", "Lights kept", "", "Watch", "Off", 0, 0}, {"frame.time", "metric", "stats", "Frame time", "ms", "Armed", "Armed", 120, 5760}};
        std::vector<std::string> enabled;
        std::string enabledMode;
        TraceQuery lastQuery;
        TraceAnswer answer;

        std::vector<TraceTopic> topics() const override { return list; }
        std::vector<std::string> enable(const std::vector<std::string>& names, const std::string& mode) override
        {
            std::vector<std::string> unknown;
            for (const std::string& name : names) {
                if (std::none_of(list.begin(), list.end(), [&](const TraceTopic& topic) { return topic.name == name; })) unknown.push_back(name);
                else enabled.push_back(name);
            }
            enabledMode = mode;
            return unknown;
        }
        std::vector<std::string> released;
        void release(const std::vector<std::string>& names) override { released.insert(released.end(), names.begin(), names.end()); }
        TraceAnswer query(const TraceQuery& query) const override
        {
            const_cast<FakeTrace*>(this)->lastQuery = query;
            return answer;
        }
    };

    struct Fixture {
        FakeTrace host;
        TraceSubscriptions subscriptions;
        TracePins pins;
        MethodTable table;
        Fixture() { registerTraceMethods(table, host, subscriptions, pins); }

        HandlerResult call(const std::string& name, const Json& params = Json::object(), Role role = Role::Controller, uint64_t connection = 5)
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            context.role = role;
            context.connection = connection;
            return table.find(name)->handler(request, context);
        }
        ErrorCode refusal(const std::string& name, const Json& params, uint64_t connection = 5)
        {
            try {
                static_cast<void>(call(name, params, Role::Controller, connection));
            } catch (const MethodError& error) {
                return error.error().code;
            }
            return ErrorCode::Internal;
        }
    };

} // namespace

TEST_CASE("the topics a client turned on are remembered for it, and a mode of Auto takes them out again")
{
    Fixture f;
    CHECK(f.pins.count() == 0);
    static_cast<void>(f.call("trace.enable", {{"topics", {"lights.kept", "frame.time"}}, {"mode", "Watch"}}, Role::Controller, 5));
    CHECK(f.pins.count() == 2);
    static_cast<void>(f.call("trace.enable", {{"topics", {"frame.time"}}, {"mode", "Auto"}}, Role::Controller, 5));
    CHECK(f.pins.count() == 1);
    CHECK(f.refusal("trace.enable", {{"topics", {"nope"}}}, 6) == ErrorCode::BadParams);
    CHECK(f.pins.count() == 1); // a refused call pins nothing
}

TEST_CASE("the four trace methods are registered, each with a summary, a schema and an example that the handler really satisfies")
{
    Fixture f;
    CHECK(f.table.list().size() == 4);
    for (const char* name : {"trace.topics", "trace.enable", "trace.query", "trace.subscribe"}) CHECK(f.table.find(name) != nullptr);
    CHECK(checkExamples(f.table) == std::vector<std::string>{});
}

TEST_CASE("who may call what: reading is for observers, turning topics on and subscribing is for the controller")
{
    Fixture f;
    CHECK(f.table.find("trace.topics")->info.role == Role::Observer);
    CHECK(f.table.find("trace.query")->info.role == Role::Observer);
    CHECK(f.table.find("trace.enable")->info.role == Role::Controller);
    CHECK(f.table.find("trace.subscribe")->info.role == Role::Controller);
}

TEST_CASE("topics lists every topic of the host with what it is and what it does now")
{
    Fixture f;
    const Json topics = f.call("trace.topics").result["topics"];
    REQUIRE(topics.size() == 2);
    CHECK(topics[0]["name"] == "lights.kept");
    CHECK(topics[0]["kind"] == "record");
    CHECK(topics[0]["level"] == "Watch");
    CHECK(topics[0]["mode"] == "Off");
    CHECK(topics[1]["unit"] == "ms");
    CHECK(topics[1]["signals"] == 120); // the work the topic has cost, counted
    CHECK(topics[1]["bytes"] == 5760);
    CHECK(topics[0]["signals"] == 0);
}

TEST_CASE("enable passes the names and the mode to the host, and a name that is not a topic is refused with the name in the data")
{
    Fixture f;
    CHECK(f.call("trace.enable", {{"topics", {"lights.kept"}}, {"mode", "Deep"}}).result["enabled"] == Json::array({"lights.kept"}));
    CHECK(f.host.enabledMode == "Deep");
    f.call("trace.enable", {{"topics", {"frame.time"}}});
    CHECK(f.host.enabledMode.empty()); // no mode: the level of each topic is the host's to decide
    try {
        static_cast<void>(f.call("trace.enable", {{"topics", {"lights.kept", "nope.nothing"}}}));
        FAIL("a name that is not a topic must be refused");
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::BadParams);
        CHECK(error.error().data["unknown"] == Json::array({"nope.nothing"}));
    }
}

TEST_CASE("enable and query are held to their limits: no topic, too many, a name too long, a mode that does not exist, a limit over the largest")
{
    Fixture f;
    const auto refused = [&](const char* name, const Json& params) {
        return !checkValue(f.table.find(name)->info.paramsSchema, params).empty();
    };
    CHECK(refused("trace.enable", {{"topics", Json::array()}}));
    CHECK(refused("trace.enable", {{"topics", std::vector<std::string>(65, "a")}}));
    CHECK(refused("trace.enable", {{"topics", {std::string(65, 'a')}}}));
    CHECK(refused("trace.enable", {{"topics", {"a"}}, {"mode", "Loud"}}));
    CHECK(refused("trace.query", {{"limit", 1001}}));
    CHECK(refused("trace.query", {{"limit", 0}}));
    CHECK(refused("trace.query", {{"from", "12abc"}}));
    CHECK(refused("trace.query", {{"filter", {{"changes", {"vanished"}}}}}));
    CHECK_FALSE(refused("trace.query", {{"limit", 1000}}));
}

TEST_CASE("a query passes what was asked to the host and tells what it answers, with the frames as text")
{
    Fixture f;
    f.host.answer.firstFrame = 3;
    f.host.answer.lastFrame = 40;
    f.host.answer.truncated = true;
    f.host.answer.records.push_back({{"frame", "12"}, {"topic", "lights.kept"}, {"data", {{"change", "entered"}, {"subject", 87}}}});
    const Json result = f.call("trace.query", {{"topics", {"lights.kept"}}, {"from", "10"}, {"to", "20"}, {"limit", 5}, {"filter", {{"subject", 87}, {"changes", {"entered", "left"}}}}}, Role::Observer).result;
    CHECK(f.host.lastQuery.topics == std::vector<std::string>{"lights.kept"});
    CHECK(f.host.lastQuery.from == 10);
    CHECK(f.host.lastQuery.to == 20);
    CHECK(f.host.lastQuery.limit == 5);
    CHECK(f.host.lastQuery.subject == 87);
    CHECK(f.host.lastQuery.changes == std::vector<std::string>{"entered", "left"});
    CHECK(result["firstFrame"] == "3");
    CHECK(result["lastFrame"] == "40");
    CHECK(result["truncated"] == true);
    CHECK(result["records"].size() == 1);
}

TEST_CASE("a query with no parameters asks for everything with the default limit, and an engine that remembers no frame answers with no range")
{
    Fixture f;
    const Json result = f.call("trace.query", Json::object(), Role::Observer).result;
    CHECK(f.host.lastQuery.topics.empty());
    CHECK_FALSE(f.host.lastQuery.from.has_value());
    CHECK(f.host.lastQuery.limit == 200);
    CHECK_FALSE(result.contains("firstFrame"));
    CHECK(result["records"].empty());
}

TEST_CASE("subscribing registers the connection, asking again replaces it, no topic ends it, and a name that is not a topic is refused")
{
    Fixture f;
    CHECK(f.call("trace.subscribe", {{"topics", {"lights.kept"}}}, Role::Controller, 7).result["subscribed"] == Json::array({"lights.kept"}));
    CHECK(f.subscriptions.has(7));
    f.call("trace.subscribe", {{"topics", {"frame.time"}}}, Role::Controller, 7);
    CHECK(f.subscriptions.count() == 1);
    f.call("trace.subscribe", {{"topics", Json::array()}}, Role::Controller, 7);
    CHECK_FALSE(f.subscriptions.has(7));
    CHECK(f.refusal("trace.subscribe", {{"topics", {"nope.nothing"}}}) == ErrorCode::BadParams);
}

TEST_CASE("more subscribers than the limit are refused as busy")
{
    Fixture f;
    for (uint64_t connection = 1; connection <= TraceSubscriptions::maxSubscribers; ++connection) f.call("trace.subscribe", {{"topics", {"frame.time"}}}, Role::Controller, connection);
    CHECK(f.refusal("trace.subscribe", {{"topics", {"frame.time"}}}, 1000) == ErrorCode::Busy);
}
