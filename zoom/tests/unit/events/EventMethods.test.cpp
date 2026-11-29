// Tests of the event methods without a socket: registered with schemas and examples that the handlers satisfy, reading after a cursor, the level of the log lines, and the limits.
#include <doctest/doctest.h>

#include "zoom/server/events/EventMethods.hpp"
#include "zoom/server/protocol/Schema.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct Fixture {
        EventLog log;
        MethodTable table;
        Fixture() { registerEventMethods(table, log); }
        Json call(const std::string& name, const Json& params = Json::object())
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            return table.find(name)->handler(request, context).result;
        }
    };

} // namespace

TEST_CASE("events.read and engine.log are registered, observers may call them, and their examples are what the handlers answer")
{
    Fixture f;
    CHECK(f.table.list().size() == 2);
    CHECK(f.table.find("events.read")->info.role == Role::Observer);
    CHECK(f.table.find("engine.log")->info.role == Role::Observer);
    CHECK(checkExamples(f.table) == std::vector<std::string>{});
}

TEST_CASE("events.read gives the events after a cursor with their numbers as text, and the cursor to ask next")
{
    Fixture f;
    f.log.events().append("state", {{"state", "paused"}});
    f.log.events().append("hitch", {{"ms", 41.5}});
    const Json all = f.call("events.read");
    REQUIRE(all["events"].size() == 2);
    CHECK(all["events"][0]["seq"] == "1");
    CHECK(all["events"][0]["kind"] == "state");
    CHECK(all["events"][1]["data"]["ms"] == 41.5);
    CHECK(all["next"] == "2");
    CHECK(all["first"] == "1");
    CHECK(all["lost"] == false);
    const Json after = f.call("events.read", {{"since", "1"}, {"max", 5}});
    REQUIRE(after["events"].size() == 1);
    CHECK(after["events"][0]["kind"] == "hitch");
    CHECK(f.call("events.read", {{"since", "2"}})["events"].empty());
}

TEST_CASE("events.read says when events after the cursor were overwritten")
{
    EventLog log;
    for (int i = 0; i < static_cast<int>(EventLog::eventCount) + 50; ++i) log.events().append("e", {{"i", i}});
    MethodTable table;
    registerEventMethods(table, log);
    Request request;
    request.id = RequestId(1);
    request.method = "events.read";
    request.params = {{"since", "5"}};
    CallContext context;
    const Json result = table.find("events.read")->handler(request, context).result;
    CHECK(result["lost"] == true);
    CHECK(result["events"].size() == 100); // the default: the oldest that are kept
}

TEST_CASE("engine.log gives the lines of the ring of at least the level asked, and its cursor moves past the ones left out")
{
    Fixture f;
    f.log.logLine("warn", "a warning", 0.0);
    f.log.logLine("error", "an error", 0.0);
    f.log.logLine("warn", "another warning", 0.0);
    const Json warnings = f.call("engine.log");
    CHECK(warnings["lines"].size() == 3);
    const Json errors = f.call("engine.log", {{"level", "error"}});
    REQUIRE(errors["lines"].size() == 1);
    CHECK(errors["lines"][0]["text"] == "an error");
    CHECK(errors["next"] == "3"); // past the warnings that were left out
    CHECK(f.call("engine.log", {{"since", "3"}})["lines"].empty());
    CHECK(f.call("engine.log", {{"level", "info"}})["lines"].size() == 3); // lower levels include these
}

TEST_CASE("the limits of the parameters: the cursor is a number as text, max is 1 to 500, the level is one of the five")
{
    Fixture f;
    const auto refused = [&](const char* name, const Json& params) { return !checkValue(f.table.find(name)->info.paramsSchema, params).empty(); };
    CHECK(refused("events.read", {{"since", "12abc"}}));
    CHECK(refused("events.read", {{"since", 12}}));
    CHECK(refused("events.read", {{"max", 0}}));
    CHECK(refused("events.read", {{"max", 501}}));
    CHECK(refused("events.read", {{"surprise", 1}}));
    CHECK_FALSE(refused("events.read", {{"since", "0"}, {"max", 500}}));
    CHECK(refused("engine.log", {{"level", "loud"}}));
    CHECK_FALSE(refused("engine.log", {{"level", "trace"}}));
}
