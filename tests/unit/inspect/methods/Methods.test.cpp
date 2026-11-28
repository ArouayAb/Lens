// Tests of the method types: the description a client reads, the errors a handler can throw, and the cancel flag.
#include <doctest/doctest.h>

#include <atomic>
#include "inspect/methods/Methods.hpp"

using namespace Lens::Internal::Inspect;
using Json = nlohmann::json;

TEST_CASE("the description of a method has what a client needs, the role by name, and deprecated only when it is")
{
    MethodInfo info;
    info.name = "capture.frame";
    info.since = "1.0";
    info.summary = "Takes a picture of the last frame.";
    info.role = Role::Observer;
    info.paramsSchema = {{"type", "object"}};
    info.resultSchema = {{"type", "object"}};
    info.errors = {ErrorCode::Unsupported, ErrorCode::TooLarge};
    info.examples = Json::array({{{"params", Json::object()}, {"result", Json::object()}}});
    Json d = describeMethod(info);
    CHECK(d["name"] == "capture.frame");
    CHECK(d["since"] == "1.0");
    CHECK(d["summary"] == "Takes a picture of the last frame.");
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
    const auto flag = std::make_shared<std::atomic<bool>>(false);
    CallContext context;
    context.cancelled = flag;
    CHECK_FALSE(context.isCancelled());
    *flag = true;
    CHECK(context.isCancelled());
}
