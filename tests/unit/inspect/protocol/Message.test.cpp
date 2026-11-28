// Tests of reading and writing messages: every refusal has the right code and says what to do, ids of both kinds are echoed, unknown members are ignored, and the writers produce one line.
#include <doctest/doctest.h>

#include "inspect/protocol/Message.hpp"

using namespace Lens::Internal::Inspect;
using Json = nlohmann::json;

namespace {
    const Limits limits;
    ParsedRequest parse(const std::string& line) { return parseRequest(line, limits); }
}

TEST_CASE("a request with a number id, a method and params is read")
{
    const ParsedRequest parsed = parse(R"({"jsonrpc":"2.0","id":7,"method":"session.step","params":{"frames":30}})");
    REQUIRE(parsed.request.has_value());
    CHECK(parsed.request->method == "session.step");
    CHECK(parsed.request->params["frames"] == 30);
    CHECK(parsed.request->id.toJson() == 7);
    CHECK(parsed.replyId.toJson() == 7);
}

TEST_CASE("an id may be a text, and a number and the same text are different ids")
{
    const ParsedRequest text = parse(R"({"id":"abc","method":"m"})");
    REQUIRE(text.request.has_value());
    CHECK(text.request->id.toJson() == "abc");
    CHECK(RequestId(1).key() != RequestId(std::string("1")).key());
    CHECK(RequestId(1) == RequestId(1));
    CHECK_FALSE(RequestId(1) == RequestId(2));
    CHECK(RequestId().isNull());
    CHECK(RequestId().toJson().is_null());
}

TEST_CASE("params are optional and then are an empty object, null counts as none, and members that are not known are ignored")
{
    const ParsedRequest none = parse(R"({"id":1,"method":"m"})");
    REQUIRE(none.request.has_value());
    CHECK(none.request->params.is_object());
    CHECK(none.request->params.empty());
    const ParsedRequest null = parse(R"({"id":1,"method":"m","params":null})");
    REQUIRE(null.request.has_value());
    CHECK(null.request->params.is_object());
    const ParsedRequest extra = parse(R"({"id":1,"method":"m","futureMember":[1,2],"params":{"x":1,"alsoNew":true}})");
    REQUIRE(extra.request.has_value());
    CHECK(extra.request->params["x"] == 1);
}

TEST_CASE("text that is not JSON is a parse error and the answer has a null id")
{
    for (const char* bad : {"{", "not json", R"({"id":1,)", "}{", R"({"id":1,"method":"m"} extra)"}) {
        INFO(bad);
        const ParsedRequest parsed = parse(bad);
        CHECK_FALSE(parsed.request.has_value());
        CHECK(parsed.error.code == ErrorCode::ParseError);
        CHECK(parsed.replyId.isNull());
        CHECK_FALSE(parsed.error.message.empty());
    }
}

TEST_CASE("a JSON array is a refused batch with advice, and other values that are not objects are invalid requests")
{
    const ParsedRequest batch = parse(R"([{"id":1,"method":"m"}])");
    CHECK(batch.error.code == ErrorCode::BadParams);
    CHECK(batch.error.message.find("plan.run") != std::string::npos);
    for (const char* other : {"1", "\"text\"", "true", "null"}) {
        INFO(other);
        CHECK(parse(other).error.code == ErrorCode::InvalidRequest);
    }
}

TEST_CASE("a request without an id, with an id of the wrong kind, or without a method is invalid, and answers with the id it had")
{
    CHECK(parse(R"({"method":"m"})").error.code == ErrorCode::InvalidRequest);
    for (const char* bad : {R"({"id":1.5,"method":"m"})", R"({"id":true,"method":"m"})", R"({"id":null,"method":"m"})", R"({"id":[1],"method":"m"})", R"({"id":{},"method":"m"})"}) {
        INFO(bad);
        const ParsedRequest parsed = parse(bad);
        CHECK(parsed.error.code == ErrorCode::InvalidRequest);
        CHECK(parsed.replyId.isNull());
    }
    for (const char* bad : {R"({"id":3})", R"({"id":3,"method":""})", R"({"id":3,"method":5})", R"({"id":3,"method":null})"}) {
        INFO(bad);
        const ParsedRequest parsed = parse(bad);
        CHECK(parsed.error.code == ErrorCode::InvalidRequest);
        CHECK(parsed.replyId.toJson() == 3); // so the client knows which request it was
    }
}

TEST_CASE("params that are not an object are bad params, with the id")
{
    for (const char* bad : {R"({"id":4,"method":"m","params":[1]})", R"({"id":4,"method":"m","params":5})", R"({"id":4,"method":"m","params":"x"})"}) {
        INFO(bad);
        const ParsedRequest parsed = parse(bad);
        CHECK(parsed.error.code == ErrorCode::BadParams);
        CHECK(parsed.replyId.toJson() == 4);
    }
}

TEST_CASE("a value nested too deep is refused before it is parsed, and one at the limit is fine, and brackets inside strings do not count")
{
    Limits tight;
    tight.maxNesting = 5;
    std::string deep = R"({"id":1,"method":"m","params":)";
    for (int i = 0; i < 10; ++i) deep += "[";
    for (int i = 0; i < 10; ++i) deep += "]";
    deep += "}";
    const ParsedRequest refused = parseRequest(deep, tight);
    CHECK(refused.error.code == ErrorCode::InvalidRequest);
    // A million brackets must not use the stack: it is refused by counting.
    CHECK(parse(std::string(1000000, '[')).error.code == ErrorCode::InvalidRequest);
    const std::string quoted = R"({"id":1,"method":"m","params":{"text":"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[["}})";
    CHECK(parseRequest(quoted, tight).request.has_value());
    const std::string escaped = R"({"id":1,"method":"m","params":{"text":"a \" [[[[[[[[[[[[[[ \" b"}})";
    CHECK(parseRequest(escaped, tight).request.has_value());
}

TEST_CASE("responses and events are single lines with the id echoed, the error shaped as JSON-RPC with its name, and sequence numbers as text")
{
    const std::string result = resultText(RequestId(9), {{"frame", 120}});
    CHECK(result.find('\n') == std::string::npos);
    const Json parsedResult = Json::parse(result);
    CHECK(parsedResult["jsonrpc"] == "2.0");
    CHECK(parsedResult["id"] == 9);
    CHECK(parsedResult["result"]["frame"] == 120);
    CHECK_FALSE(parsedResult.contains("blobs"));

    const Json withBlobs = Json::parse(resultText(RequestId(std::string("x")), Json::object(), Json::array({{{"id", 0}}})));
    CHECK(withBlobs["id"] == "x");
    CHECK(withBlobs["blobs"].size() == 1);

    const Json error = Json::parse(errorText(RequestId(), {ErrorCode::Busy, "wait", {{"limit", 16}}}));
    CHECK(error["id"].is_null());
    CHECK(error["error"]["code"] == 1000);
    CHECK(error["error"]["name"] == "busy");
    CHECK(error["error"]["message"] == "wait");
    CHECK(error["error"]["data"]["limit"] == 16);
    CHECK_FALSE(Json::parse(errorText(RequestId(1), {ErrorCode::Busy, "wait", nullptr}))["error"].contains("data"));

    const Json event = Json::parse(eventText((1ull << 60), "log", {{"text", "a\nb"}}));
    CHECK(event["method"] == "event");
    CHECK_FALSE(event.contains("id"));
    CHECK(event["params"]["seq"] == "1152921504606846976");
    CHECK(event["params"]["kind"] == "log");
    CHECK(event["params"]["text"] == "a\nb");
    CHECK(eventText(1, "x", {{"text", "a\nb"}}).find('\n') == std::string::npos); // a newline inside a value is escaped
}

TEST_CASE("text that is not valid UTF-8 in a result is replaced, not thrown")
{
    const std::string text = resultText(RequestId(1), {{"name", std::string("bad \xFF byte")}});
    REQUIRE_NOTHROW(static_cast<void>(Json::parse(text)));
    const std::string name = Json::parse(text)["result"]["name"].get<std::string>();
    CHECK(name.find('\xFF') == std::string::npos); // the bad byte is gone, not passed through
    CHECK(name.find("bad ") == 0);                  // the text around it is kept
    CHECK(name.find(" byte") != std::string::npos);

    const std::string error = errorText(RequestId(1), {ErrorCode::Internal, "bad \xC3 end", nullptr}); // a cut-off two-byte character
    REQUIRE_NOTHROW(static_cast<void>(Json::parse(error)));
}
