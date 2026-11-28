// Tests of the method types: the simple table (find, list in order, duplicates refused), the description a client reads, the errors a handler can throw, and the cancel flag.
#include <doctest/doctest.h>

#include <atomic>
#include "inspect/Methods.hpp"

using namespace Lens::Internal::Inspect;
using Json = nlohmann::json;

namespace {
    Method method(const std::string& name, Role role = Role::Observer)
    {
        Method m;
        m.info.name = name;
        m.info.since = "1.0";
        m.info.role = role;
        m.handler = [](const Request&, CallContext&) { return HandlerResult{}; };
        return m;
    }
}

TEST_CASE("methods are found by name and listed in the order of their names")
{
    SimpleMethodTable table;
    table.add(method("world.get"));
    table.add(method("session.step", Role::Controller));
    table.add(method("capture.frame"));
    REQUIRE(table.find("session.step") != nullptr);
    CHECK(table.find("session.step")->info.role == Role::Controller);
    CHECK(table.find("nothing.here") == nullptr);
    const auto all = table.list();
    REQUIRE(all.size() == 3);
    CHECK(all[0]->info.name == "capture.frame");
    CHECK(all[1]->info.name == "session.step");
    CHECK(all[2]->info.name == "world.get");
}

TEST_CASE("a method with no name, or a name that is taken, is refused")
{
    SimpleMethodTable table;
    CHECK_THROWS_AS(table.add(method("")), std::invalid_argument);
    table.add(method("a.b"));
    CHECK_THROWS_WITH_AS(table.add(method("a.b")), doctest::Contains("a.b"), std::invalid_argument);
}

TEST_CASE("the description of a method has what a client needs, the role by name, and deprecated only when it is")
{
    MethodInfo info;
    info.name = "capture.frame";
    info.since = "1.0";
    info.role = Role::Observer;
    info.paramsSchema = {{"type", "object"}};
    info.resultSchema = {{"type", "object"}};
    info.errors = {ErrorCode::Unsupported, ErrorCode::TooLarge};
    info.examples = Json::array({{{"params", Json::object()}, {"result", Json::object()}}});
    Json d = describeMethod(info);
    CHECK(d["name"] == "capture.frame");
    CHECK(d["since"] == "1.0");
    CHECK(d["role"] == "observer");
    CHECK(d["params"]["type"] == "object");
    CHECK(d["errors"] == Json::array({"unsupported", "too_large"}));
    CHECK(d["examples"].size() == 1);
    CHECK_FALSE(d.contains("deprecated"));
    info.deprecated = true;
    info.role = Role::Controller;
    d = describeMethod(info);
    CHECK(d["deprecated"] == true);
    CHECK(d["role"] == "controller");
}

TEST_CASE("a handler's error carries its code, message and data")
{
    try {
        throw MethodError(ErrorCode::NotPaused, "pause first", {{"state", "running"}});
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::NotPaused);
        CHECK(std::string(error.what()) == "pause first");
        CHECK(error.error().data["state"] == "running");
    }
}

TEST_CASE("the context says whether the request was cancelled, and a context with no flag never is")
{
    CallContext none;
    CHECK_FALSE(none.isCancelled());
    std::atomic<bool> flag{false};
    CallContext context;
    context.cancelled = &flag;
    CHECK_FALSE(context.isCancelled());
    flag = true;
    CHECK(context.isCancelled());
}
