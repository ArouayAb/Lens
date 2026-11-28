// Tests of the schema subset: what a schema may say (and that anything else is refused when the method is registered), and what a value must be to fit it, with the path and advice of each fault.
#include <doctest/doctest.h>

#include "inspect/protocol/Schema.hpp"

using namespace Lens::Internal::Inspect;
using Json = nlohmann::json;

namespace {
    const Json region = Json::parse(R"({
        "type": "object", "required": ["x", "y"], "additionalProperties": false,
        "properties": {
            "x": {"type": "integer", "minimum": 0},
            "y": {"type": "integer", "minimum": 0, "maximum": 4096},
            "channels": {"type": "array", "items": {"enum": ["color", "depth"]}, "minItems": 1, "maxItems": 2},
            "label": {"type": "string", "minLength": 1, "maxLength": 8},
            "frame": {"type": "string", "format": "uint64"},
            "delta": {"type": ["number", "null"]}
        }})");

    std::string first(const Json& value) { const auto issues = checkValue(region, value); return issues.empty() ? "" : issues.front().path + ": " + issues.front().message; }
}

TEST_CASE("a schema made of the supported keywords is fine, including the notes that are not checked")
{
    CHECK(checkSchema(region).empty());
    CHECK(checkSchema(Json::parse(R"({"type":"object","title":"t","description":"d","default":{},"examples":[{}]})")).empty());
}

TEST_CASE("a schema with a keyword that is not supported, a wrong type name or a malformed rule is refused with where and why")
{
    auto problem = [](const char* text) { const auto issues = checkSchema(Json::parse(text)); return issues.empty() ? std::string() : issues.front().path + ": " + issues.front().message; };
    CHECK(problem(R"({"type":"object","oneOf":[]})").find("oneOf is not supported") != std::string::npos);
    CHECK(problem(R"({"$ref":"#/x"})").find("$ref") != std::string::npos);
    CHECK(problem(R"({"type":"date"})").find("type is one of") != std::string::npos);
    CHECK(problem(R"({"type":[]})").find("at least one") != std::string::npos);
    CHECK(problem(R"({"type":"object","required":"x"})").find("list of member names") != std::string::npos);
    CHECK(problem(R"({"type":"object","properties":{"a":{}},"required":["b"]})").find("no schema in properties") != std::string::npos);
    CHECK(problem(R"({"type":"object","properties":{"a":{"type":"nope"}}})").find("schema.properties.a.type") != std::string::npos); // the path says where
    CHECK(problem(R"({"type":"object","additionalProperties":{}})").find("true or false") != std::string::npos);
    CHECK(problem(R"({"enum":[]})").find("enum") != std::string::npos);
    CHECK(problem(R"({"minimum":"a"})").find("minimum is a number") != std::string::npos);
    CHECK(problem(R"({"minLength":-1})").find("minLength") != std::string::npos);
    CHECK(problem(R"({"type":"string","format":"date"})").find("uint64 or int64") != std::string::npos);
    CHECK(problem("[1]").find("JSON object") != std::string::npos);
}

TEST_CASE("a value that fits is accepted")
{
    CHECK(first({{"x", 0}, {"y", 4096}}).empty());
    CHECK(first({{"x", 5}, {"y", 5}, {"channels", {"color", "depth"}}, {"label", "front"}, {"frame", "1152921504606846976"}, {"delta", nullptr}}).empty());
    CHECK(first({{"x", 5}, {"y", 5}, {"delta", 0.5}}).empty());
}

TEST_CASE("each fault is reported with its path and says what was expected")
{
    CHECK(first({{"y", 1}}) == "params.x: is required");
    CHECK(first({{"x", "1"}, {"y", 1}}) == "params.x: expected integer, found a text");
    CHECK(first({{"x", 1.5}, {"y", 1}}) == "params.x: expected integer, found a decimal number");
    CHECK(first({{"x", -1}, {"y", 1}}) == "params.x: must be at least 0");
    CHECK(first({{"x", 1}, {"y", 5000}}) == "params.y: must be at most 4096");
    CHECK(first({{"x", 1}, {"y", 1}, {"extra", 1}}) == "params.extra: is not a known member");
    CHECK(first({{"x", 1}, {"y", 1}, {"channels", Json::array()}}) == "params.channels: must have at least 1 items");
    CHECK(first({{"x", 1}, {"y", 1}, {"channels", {"color", "depth", "color"}}}) == "params.channels: must have at most 2 items");
    CHECK(first({{"x", 1}, {"y", 1}, {"channels", {"velocity"}}}).find("params.channels[0]: expected one of \"color\", \"depth\"") == 0); // the index is in the path
    CHECK(first({{"x", 1}, {"y", 1}, {"label", ""}}) == "params.label: must have at least 1 characters");
    CHECK(first({{"x", 1}, {"y", 1}, {"label", "much too long"}}) == "params.label: must have at most 8 characters");
    CHECK(first({{"x", 1}, {"y", 1}, {"delta", "fast"}}) == "params.delta: expected number or null, found a text");
    CHECK(first(Json::array()) == "params: expected object, found a list");
}

TEST_CASE("64-bit numbers are text: uint64 and int64 accept whole numbers as text and refuse everything else")
{
    const Json u = {{"type", "string"}, {"format", "uint64"}};
    const Json i = {{"type", "string"}, {"format", "int64"}};
    for (const char* good : {"0", "18446744073709551615", "1152921504606846976"}) CHECK(checkValue(u, good).empty());
    for (const char* bad : {"", "-1", "1.5", " 1", "18446744073709551616", "0x10", "abc"}) CHECK_FALSE(checkValue(u, bad).empty());
    for (const char* good : {"0", "-9223372036854775808", "9223372036854775807"}) CHECK(checkValue(i, good).empty());
    for (const char* bad : {"", "-", "1.5", "9223372036854775808", "--1", "1-"}) CHECK_FALSE(checkValue(i, bad).empty());
    CHECK_FALSE(checkValue(u, 5).empty()); // a number is not the text of one
}

TEST_CASE("the report is limited, so a huge faulty value does not make a huge answer")
{
    Json many = Json::array();
    for (int n = 0; n < 1000; ++n) many.push_back("x");
    const Json schema = {{"type", "array"}, {"items", {{"type", "integer"}}}};
    CHECK(checkValue(schema, many).size() == 8);
    CHECK(checkValue(schema, many, "params", 3).size() == 3);
}
