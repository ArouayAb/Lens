// Tests of the method table: what a method must have to be registered (and every problem told at once), the two ways in and the names each allows, the freeze, and what is made from the table:
// hello and describe (in the connection tests), the contract test over the examples, and the generated reference.
#include <doctest/doctest.h>

#include "inspect/methods/MethodTable.hpp"

using namespace Lens::Internal::Inspect;
using Json = nlohmann::json;

namespace {

    Method method(const std::string& name, Role role = Role::Observer)
    {
        Method m;
        m.info.name = name;
        m.info.since = "1.0";
        m.info.summary = "Does a thing.";
        m.info.role = role;
        m.info.paramsSchema = Json::parse(R"({"type":"object","properties":{"frames":{"type":"integer","minimum":1}},"required":["frames"]})");
        m.info.resultSchema = Json::parse(R"({"type":"object","properties":{"frame":{"type":"string","format":"uint64"}},"required":["frame"]})");
        m.info.examples = Json::parse(R"([{"params":{"frames":3},"result":{"frame":"3"}}])");
        m.handler = [](const Request&, CallContext&) { return HandlerResult{{{"frame", "3"}}, {}}; };
        return m;
    }

    std::string whyRefused(const std::function<void()>& add)
    {
        try {
            add();
        } catch (const std::invalid_argument& error) {
            return error.what();
        }
        return "";
    }

} // namespace

TEST_CASE("methods are found by name and listed in the order of their names")
{
    MethodTable table;
    table.addCore(method("world.get"));
    table.addCore(method("session.step", Role::Controller));
    table.addCore(method("capture.frame"));
    REQUIRE(table.find("session.step") != nullptr);
    CHECK(table.find("session.step")->info.role == Role::Controller);
    CHECK(table.find("nothing.here") == nullptr);
    const auto all = table.list();
    REQUIRE(all.size() == 3);
    CHECK(all[0]->info.name == "capture.frame");
    CHECK(all[1]->info.name == "session.step");
    CHECK(all[2]->info.name == "world.get");
}

TEST_CASE("a name that is taken is refused, and the table keeps the first")
{
    MethodTable table;
    table.addCore(method("a.b"));
    Method other = method("a.b");
    other.info.summary = "Another.";
    CHECK(whyRefused([&] { table.addCore(other); }).find("already taken") != std::string::npos);
    CHECK(table.list().size() == 1);
    CHECK(table.find("a.b")->info.summary == "Does a thing.");
}

TEST_CASE("a method may not claim a protocol version newer than the engine speaks")
{
    MethodTable table;
    Method newer = method("a.b");
    newer.info.since = "1.1";
    CHECK(whyRefused([&] { table.addCore(newer); }).find("since must be a protocol version") != std::string::npos);
    newer.info.since = "0.9";
    CHECK_NOTHROW(table.addCore(newer));
    for (const char* bad : {"", "1", "1.", ".1", "a.b", "-1.0", "1.0.0"}) {
        Method m = method(std::string("c.") + "d" + std::to_string(table.list().size()));
        m.info.since = bad;
        CHECK_MESSAGE(!whyRefused([&] { table.addCore(m); }).empty(), "since should be refused: ", bad);
    }
}

TEST_CASE("names are domain.verb: lowercase start, letters and digits, at least two parts")
{
    MethodTable table;
    for (const char* good : {"session.step", "session.setInspectMode", "a.b.c", "trace2.q1"}) CHECK_NOTHROW(table.addCore(method(good)));
    for (const char* bad : {"", "step", "Session.step", "session.", ".step", "session..step", "session.1step", "session.step now", "session-step", "hello", "describe", "cancel"}) {
        CHECK_MESSAGE(!whyRefused([&] { table.addCore(method(bad)); }).empty(), "should be refused: ", bad);
    }
}

TEST_CASE("a method that lacks something is refused, and the message lists every problem at once")
{
    MethodTable table;
    Method bad = method("a.b");
    bad.info.summary.clear();
    bad.info.since = "9.0";
    bad.handler = nullptr;
    bad.info.examples = Json::array();
    const std::string why = whyRefused([&] { table.addCore(bad); });
    CHECK(why.find("a.b") != std::string::npos);
    CHECK(why.find("since must be a protocol version") != std::string::npos);
    CHECK(why.find("needs a summary") != std::string::npos);
    CHECK(why.find("needs a handler") != std::string::npos);
    CHECK(why.find("at least one example") != std::string::npos);
    CHECK(table.list().empty()); // nothing was added
}

TEST_CASE("the schemas must be valid and have type object at the top")
{
    MethodTable table;
    Method wrongKeyword = method("a.b");
    wrongKeyword.info.paramsSchema = Json::parse(R"({"type":"object","oneOf":[]})");
    CHECK(whyRefused([&] { table.addCore(wrongKeyword); }).find("the params schema: schema.oneOf") != std::string::npos);
    Method notObject = method("a.c");
    notObject.info.resultSchema = Json::parse(R"({"type":"string"})");
    CHECK(whyRefused([&] { table.addCore(notObject); }).find("the result schema must have type: object") != std::string::npos);
    Method empty = method("a.d");
    empty.info.paramsSchema = Json::object();
    CHECK(whyRefused([&] { table.addCore(empty); }).find("type: object at the top") != std::string::npos);
}

TEST_CASE("an example must fit the schemas, so the documentation cannot say what the engine would refuse")
{
    MethodTable table;
    Method badParams = method("a.b");
    badParams.info.examples = Json::parse(R"([{"params":{"frames":0},"result":{"frame":"3"}}])");
    CHECK(whyRefused([&] { table.addCore(badParams); }).find("example 0 params.frames: must be at least 1") != std::string::npos);
    Method badResult = method("a.c");
    badResult.info.examples = Json::parse(R"([{"params":{"frames":1},"result":{"frame":3}}])");
    CHECK(whyRefused([&] { table.addCore(badResult); }).find("example 0 result.frame: expected string") != std::string::npos);
    Method shape = method("a.d");
    shape.info.examples = Json::parse(R"([{"params":{"frames":1}}])");
    CHECK(whyRefused([&] { table.addCore(shape); }).find("example 0 needs params and result") != std::string::npos);
}

TEST_CASE("the engine's methods and a game's are kept apart by name")
{
    MethodTable table;
    CHECK(whyRefused([&] { table.addCore(method("ext.bench.nextScene")); }).find("use addExtension") != std::string::npos);
    CHECK_NOTHROW(table.addExtension("bench", method("ext.bench.nextScene")));
    CHECK_NOTHROW(table.addExtension("bench", method("ext.bench.nextScene.fast"))); // more parts are fine
    CHECK(whyRefused([&] { table.addExtension("bench", method("ext.other.nextScene")); }).find("ext.bench.<verb>") != std::string::npos); // another game's name
    CHECK(whyRefused([&] { table.addExtension("bench", method("session.step")); }).find("ext.bench.<verb>") != std::string::npos);        // a core name
    CHECK(whyRefused([&] { table.addExtension("bench", method("ext.bench.")); }).find("ext.bench.<verb>") != std::string::npos);
    for (const char* bad : {"", "Bench", "1bench", "my-game", "a.b"}) CHECK_FALSE(whyRefused([&] { table.addExtension(bad, method("ext.x.y")); }).empty());
    CHECK(table.find("ext.bench.nextScene") != nullptr);
}

TEST_CASE("a frozen table refuses every addition and is only read from then on")
{
    MethodTable table;
    table.addCore(method("a.b"));
    CHECK_FALSE(table.frozen());
    table.freeze();
    CHECK(table.frozen());
    CHECK(whyRefused([&] { table.addCore(method("a.c")); }).find("frozen") != std::string::npos);
    CHECK(whyRefused([&] { table.addExtension("bench", method("ext.bench.x")); }).find("frozen") != std::string::npos);
    CHECK(table.list().size() == 1);
}

TEST_CASE("the contract test runs every example against its handler and checks the answer against the result schema")
{
    MethodTable table;
    table.addCore(method("a.good"));
    CHECK(checkExamples(table).empty());

    Method wrongShape = method("a.shape");
    wrongShape.handler = [](const Request&, CallContext&) { return HandlerResult{{{"frame", 3}}, {}}; }; // a number where the schema says text
    table.addCore(wrongShape);
    Method refuses = method("a.refuses");
    refuses.handler = [](const Request&, CallContext&) -> HandlerResult { throw MethodError(ErrorCode::NotPaused, "pause first"); };
    table.addCore(refuses);
    Method crashes = method("a.crashes");
    crashes.handler = [](const Request&, CallContext&) -> HandlerResult { throw std::runtime_error("boom"); };
    table.addCore(crashes);

    Method strange = method("a.strange");
    strange.handler = [](const Request&, CallContext&) -> HandlerResult { throw 7; };
    table.addCore(strange);

    const auto failures = checkExamples(table);
    REQUIRE(failures.size() == 4);
    CHECK(failures[0].find("a.crashes example 0: the handler threw: boom") == 0);
    CHECK(failures[1].find("a.refuses example 0: the handler refused its own example: pause first") == 0);
    CHECK(failures[2].find("a.shape example 0: result.frame: expected string") == 0);
    CHECK(failures[3].find("a.strange example 0: the handler threw something that is not an exception") == 0);
    CHECK(checkExamples(table, [](const Method& m) { return m.info.name != "a.good"; }).empty()); // methods that cannot run here are skipped
}

TEST_CASE("the reference lists every method with its summary, role, schemas, errors and examples")
{
    MethodTable table;
    Method step = method("session.step", Role::Controller);
    step.info.errors = {ErrorCode::NotPaused, ErrorCode::Cancelled};
    step.info.deprecated = true;
    table.addCore(step);
    table.addCore(method("capture.frame"));
    const std::string text = referenceMarkdown(table);
    CHECK(text.find("Generated from the method table") != std::string::npos);
    CHECK(text.find("## `capture.frame`") < text.find("## `session.step`")); // the order of names
    CHECK(text.find("[`session.step`](#sessionstep) Does a thing.") != std::string::npos);
    CHECK(text.find("Role: controller. **Deprecated.**") != std::string::npos);
    CHECK(text.find("Role: observer.") != std::string::npos);
    CHECK(text.find("`not_paused`, `cancelled`") != std::string::npos);
    CHECK(text.find("\"frames\": 3") != std::string::npos); // the example
    CHECK(text.find("\"minimum\": 1") != std::string::npos); // the schema
    CHECK(referenceMarkdown(MethodTable()).find("##") == std::string::npos); // no methods, no sections
}
