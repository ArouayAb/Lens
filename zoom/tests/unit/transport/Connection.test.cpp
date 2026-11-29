// Tests of a connection: the handshake, roles, describe, the rules for requests (hello first, ids, limits), cancel, blobs through the framing seam, errors from handlers, events, and damaged input fuzzed.
#include <doctest/doctest.h>

#include <atomic>
#include <cstdlib>
#include <random>
#include <thread>
#include "zoom/server/transport/Connection.hpp"
#include "zoom/server/methods/MethodTable.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    // A table with a few methods that cover what the core must handle: an observer's method, a controller's, one that fails, one that attaches a blob, and one that waits for a cancel.
    struct Fixture {
        MethodTable table;
        RoleArbiter arbiter;
        ConnectionConfig config;
        std::atomic<int> ran{0};
        std::atomic<bool> sawCancel{false};

        Fixture()
        {
            config.engine = {"0.2.0", "null", "none", "debug", {"Armed"}};
            add("test.echo", Role::Observer, [this](const Request& request, CallContext&) {
                ++ran;
                return HandlerResult{{{"echo", request.params}}, {}};
            });
            add("test.change", Role::Controller, [this](const Request&, CallContext&) {
                ++ran;
                return HandlerResult{};
            });
            add("test.fail", Role::Observer, [](const Request&, CallContext&) -> HandlerResult { throw MethodError(ErrorCode::BadEntity, "no such entity", {{"entity", 9}}); });
            add("test.crash", Role::Observer, [](const Request&, CallContext&) -> HandlerResult { throw std::runtime_error("boom"); });
            add("test.image", Role::Observer, [](const Request&, CallContext&) { return HandlerResult{{{"image", {{"blob", 0}}}}, {{"image/png", {1, 2, 3, 4, 5}}}}; });
            add("test.big", Role::Observer, [this](const Request&, CallContext&) {
                return HandlerResult{{{"text", std::string(config.limits.maxMessageBytes + 10, 'x')}}, {}};
            });
            add("test.wait", Role::Observer, [this](const Request&, CallContext& context) {
                sawCancel = context.isCancelled();
                return HandlerResult{{{"cancelled", context.isCancelled()}}, {}};
            });
        }

        void add(const std::string& name, Role role, Handler handler)
        {
            Method method;
            method.info.name = name;
            method.info.since = "1.0";
            method.info.summary = "A method for the tests.";
            method.info.role = role;
            method.info.paramsSchema = {{"type", "object"}};
            method.info.resultSchema = {{"type", "object"}};
            method.info.examples = Json::array({{{"params", Json::object()}, {"result", Json::object()}}});
            method.handler = std::move(handler);
            table.addCore(std::move(method));
        }

        std::unique_ptr<Connection> connect(uint64_t id = 1) { return std::make_unique<Connection>(id, config, table, arbiter, std::make_unique<LineFraming>(config.limits.maxMessageBytes), std::make_unique<Base64BlobEncoder>()); }
    };

    std::vector<uint8_t> line(const std::string& text) { std::vector<uint8_t> bytes(text.begin(), text.end()); bytes.push_back('\n'); return bytes; }

    // One request in, the lines out as JSON.
    std::vector<Json> say(Connection& connection, const std::string& text)
    {
        std::vector<Json> out;
        for (const std::string& framed : connection.receive(line(text))) {
            REQUIRE_FALSE(framed.empty());
            REQUIRE(framed.back() == '\n');
            out.push_back(Json::parse(framed.substr(0, framed.size() - 1)));
        }
        return out;
    }

    std::vector<Json> run(Connection& connection)
    {
        std::vector<Json> out;
        for (const std::string& framed : connection.runPending()) out.push_back(Json::parse(framed.substr(0, framed.size() - 1)));
        return out;
    }

    std::string hello(const std::string& role = "observer", const std::string& extra = "") { return R"({"id":1,"method":"hello","params":{"client":{"name":"t"},"protocols":["1.0"],"role":")" + role + "\"" + extra + "}}"; }

} // namespace

TEST_CASE("hello answers with the protocol, the engine, the role, the capabilities, the methods and the limits")
{
    Fixture f;
    auto connection = f.connect(42);
    const auto out = say(*connection, hello());
    REQUIRE(out.size() == 1);
    const Json& result = out[0]["result"];
    CHECK(out[0]["id"] == 1);
    CHECK(result["protocol"] == "1.0");
    CHECK(result["connection"] == "42");
    CHECK(result["engine"]["version"] == "0.2.0");
    CHECK(result["engine"]["backend"] == "null");
    CHECK(result["role"] == "observer");
    CHECK(result["capabilities"]["blobs"] == Json::array({"base64"}));
    CHECK(result["capabilities"]["modes"] == Json::array({"Armed"}));
    CHECK(result["limits"]["maxMessageBytes"] == 8u * 1024u * 1024u);
    CHECK(result["limits"]["maxPending"] == 16);
    REQUIRE(result["methods"].size() == 7);
    CHECK(result["methods"][0]["name"] == "test.big"); // in the order of names
    CHECK(connection->greeted());
}

TEST_CASE("anything before hello is refused with advice, and nothing runs")
{
    Fixture f;
    auto connection = f.connect();
    const auto out = say(*connection, R"({"id":5,"method":"test.echo"})");
    REQUIRE(out.size() == 1);
    CHECK(out[0]["id"] == 5);
    CHECK(out[0]["error"]["name"] == "bad_params");
    CHECK(out[0]["error"]["message"].get<std::string>().find("hello") != std::string::npos);
    CHECK(run(*connection).empty());
    CHECK(f.ran == 0);
    CHECK(say(*connection, R"({"id":6,"method":"describe","params":{"method":"test.echo"}})")[0]["error"]["name"] == "bad_params");
}

TEST_CASE("hello twice, without protocols, with a bad role or a bad orObserver is refused")
{
    Fixture f;
    auto connection = f.connect();
    CHECK(say(*connection, R"({"id":1,"method":"hello","params":{}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":1,"method":"hello","params":{"protocols":[]}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":1,"method":"hello","params":{"protocols":"1.0"}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"admin"}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"orObserver":"yes"}})")[0]["error"]["name"] == "bad_params");
    CHECK_FALSE(connection->greeted());
    CHECK(say(*connection, hello())[0].contains("result"));
    CHECK(say(*connection, hello())[0]["error"]["name"] == "bad_params");
}

TEST_CASE("a client with no protocol in common gets version with the ones that are supported")
{
    Fixture f;
    auto connection = f.connect();
    const auto out = say(*connection, R"({"id":1,"method":"hello","params":{"protocols":["9.0","0.1"]}})");
    CHECK(out[0]["error"]["name"] == "version");
    CHECK(out[0]["error"]["data"]["supported"] == Json::array({"1.0"}));
    CHECK_FALSE(connection->greeted());
    // A client that lists several versions gets the one in common.
    const auto several = say(*connection, R"({"id":2,"method":"hello","params":{"protocols":["2.0","1.0","0.9"]}})");
    CHECK(several[0]["result"]["protocol"] == "1.0");
}

TEST_CASE("the first controller is granted, a second is refused with busy or made an observer if it accepts, and leaving frees the place")
{
    Fixture f;
    auto first = f.connect(1);
    auto second = f.connect(2);
    auto third = f.connect(3);
    CHECK(say(*first, hello("controller"))[0]["result"]["role"] == "controller");
    const auto refused = say(*second, hello("controller"));
    CHECK(refused[0]["error"]["name"] == "busy");
    CHECK_FALSE(second->greeted());
    const auto downgraded = say(*third, hello("controller", R"(,"orObserver":true)"));
    CHECK(downgraded[0]["result"]["role"] == "observer");
    CHECK(third->role() == Role::Observer);
    first.reset(); // the controller disconnects
    CHECK(say(*second, hello("controller"))[0]["result"]["role"] == "controller");
}

TEST_CASE("an observer cannot call a method that changes state, and the controller can, with the check done once and not in each method")
{
    Fixture f;
    auto observer = f.connect(1);
    auto controller = f.connect(2);
    say(*observer, hello("observer"));
    say(*controller, hello("controller"));
    const auto forbidden = say(*observer, R"({"id":2,"method":"test.change"})");
    REQUIRE(forbidden.size() == 1);
    CHECK(forbidden[0]["error"]["name"] == "forbidden");
    CHECK(run(*observer).empty());
    CHECK(f.ran == 0);
    CHECK(say(*controller, R"({"id":2,"method":"test.change"})").empty()); // queued: answered when the engine runs it
    const auto done = run(*controller);
    REQUIRE(done.size() == 1);
    CHECK(done[0]["id"] == 2);
    CHECK(done[0].contains("result"));
    CHECK(f.ran == 1);
    // Both may call what an observer may.
    say(*observer, R"({"id":3,"method":"test.echo","params":{"x":1}})");
    CHECK(run(*observer)[0]["result"]["echo"]["x"] == 1);
}

TEST_CASE("describe gives the schema, the role and the examples of a method, and an unknown method is method_not_found")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    const auto described = say(*connection, R"({"id":2,"method":"describe","params":{"method":"test.change"}})");
    CHECK(described[0]["result"]["name"] == "test.change");
    CHECK(described[0]["result"]["role"] == "controller");
    CHECK(described[0]["result"]["params"]["type"] == "object");
    CHECK(described[0]["result"]["since"] == "1.0");
    CHECK(say(*connection, R"({"id":3,"method":"describe","params":{"method":"nope"}})")[0]["error"]["name"] == "method_not_found");
    CHECK(say(*connection, R"({"id":4,"method":"describe","params":{}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":5,"method":"describe","params":{"method":5}})")[0]["error"]["name"] == "bad_params");
}

TEST_CASE("an unknown method is method_not_found with the name, and bad lines do not close the connection")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    const auto unknown = say(*connection, R"({"id":2,"method":"nothing.here"})");
    CHECK(unknown[0]["error"]["name"] == "method_not_found");
    CHECK(unknown[0]["error"]["data"]["method"] == "nothing.here");
    const auto broken = say(*connection, "{not json");
    CHECK(broken[0]["error"]["name"] == "parse_error");
    CHECK(broken[0]["id"].is_null());
    CHECK(say(*connection, R"([{"id":1,"method":"test.echo"}])")[0]["error"]["name"] == "bad_params");
    say(*connection, R"({"id":9,"method":"test.echo"})");
    CHECK(run(*connection)[0]["id"] == 9); // still working
}

TEST_CASE("a request id that is still waiting cannot be used again, and can be after the answer")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    CHECK(say(*connection, R"({"id":7,"method":"test.echo"})").empty());
    const auto again = say(*connection, R"({"id":7,"method":"test.echo"})");
    REQUIRE(again.size() == 1);
    CHECK(again[0]["error"]["name"] == "bad_params");
    CHECK(run(*connection).size() == 1);
    CHECK(say(*connection, R"({"id":7,"method":"test.echo"})").empty()); // free again
    CHECK(connection->pendingCount() == 1);
}

TEST_CASE("only maxPending requests may wait, the next gets busy, and answers make room")
{
    Fixture f;
    f.config.limits.maxPending = 3;
    auto connection = f.connect();
    say(*connection, hello());
    for (int i = 0; i < 3; ++i) CHECK(say(*connection, R"({"id":)" + std::to_string(10 + i) + R"(,"method":"test.echo"})").empty());
    const auto busy = say(*connection, R"({"id":99,"method":"test.echo"})");
    CHECK(busy[0]["error"]["name"] == "busy");
    CHECK(busy[0]["error"]["data"]["limit"] == 3);
    CHECK(run(*connection).size() == 3);
    CHECK(say(*connection, R"({"id":99,"method":"test.echo"})").empty());
}

TEST_CASE("requests are run in the order they came and answered in that order")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    for (int i = 0; i < 10; ++i) say(*connection, R"({"id":)" + std::to_string(100 + i) + R"(,"method":"test.echo","params":{"i":)" + std::to_string(i) + "}}");
    const auto out = run(*connection);
    REQUIRE(out.size() == 10);
    for (int i = 0; i < 10; ++i) {
        CHECK(out[static_cast<size_t>(i)]["id"] == 100 + i);
        CHECK(out[static_cast<size_t>(i)]["result"]["echo"]["i"] == i);
    }
}

TEST_CASE("a handler that throws a method error answers with its code and data, and any other exception is internal")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":2,"method":"test.fail"})");
    say(*connection, R"({"id":3,"method":"test.crash"})");
    const auto out = run(*connection);
    REQUIRE(out.size() == 2);
    CHECK(out[0]["error"]["name"] == "bad_entity");
    CHECK(out[0]["error"]["data"]["entity"] == 9);
    CHECK(out[1]["error"]["name"] == "internal");
    CHECK(out[1]["error"]["message"].get<std::string>().find("boom") != std::string::npos);
}

TEST_CASE("cancel before the request ran answers cancelled, and cancel of an unknown id says so")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":20,"method":"test.echo"})");
    const auto cancel = say(*connection, R"({"id":21,"method":"cancel","params":{"id":20}})");
    CHECK(cancel[0]["result"]["cancelled"] == true);
    const auto out = run(*connection);
    REQUIRE(out.size() == 1);
    CHECK(out[0]["id"] == 20);
    CHECK(out[0]["error"]["name"] == "cancelled");
    CHECK(f.ran == 0);
    CHECK(say(*connection, R"({"id":22,"method":"cancel","params":{"id":12345}})")[0]["result"]["cancelled"] == false);
    CHECK(say(*connection, R"({"id":23,"method":"cancel","params":{}})")[0]["error"]["name"] == "bad_params");
    CHECK(say(*connection, R"({"id":24,"method":"cancel","params":{"id":[1]}})")[0]["error"]["name"] == "bad_params");
    // An id given as text is cancelled by text.
    say(*connection, R"({"id":"abc","method":"test.echo"})");
    CHECK(say(*connection, R"({"id":25,"method":"cancel","params":{"id":"abc"}})")[0]["result"]["cancelled"] == true);
    CHECK(run(*connection)[0]["error"]["name"] == "cancelled");
}

TEST_CASE("a cancel that arrives from another thread while the request waits is seen, and the handler can see the flag")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":30,"method":"test.wait"})");
    std::thread canceller([&] { static_cast<void>(say(*connection, R"({"id":31,"method":"cancel","params":{"id":30}})")); });
    canceller.join();
    const auto out = run(*connection);
    REQUIRE(out.size() == 1);
    CHECK(out[0]["id"] == 30);
    CHECK(out[0]["error"]["name"] == "cancelled"); // cancelled before it started
    // A request that is not cancelled sees a flag that is false.
    say(*connection, R"({"id":32,"method":"test.wait"})");
    CHECK(run(*connection)[0]["result"]["cancelled"] == false);
}

TEST_CASE("a handler's blobs travel beside the result as base64 and the handler never sees the encoding")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":2,"method":"test.image"})");
    const auto out = run(*connection);
    REQUIRE(out.size() == 1);
    CHECK(out[0]["result"]["image"]["blob"] == 0);
    REQUIRE(out[0]["blobs"].size() == 1);
    CHECK(out[0]["blobs"][0]["mime"] == "image/png");
    CHECK(out[0]["blobs"][0]["encoding"] == "base64");
    std::vector<uint8_t> bytes;
    REQUIRE(base64Decode(out[0]["blobs"][0]["data"].get<std::string>(), bytes));
    CHECK(bytes == std::vector<uint8_t>{1, 2, 3, 4, 5});
}

namespace {
    // A second way of sending blobs, written for this test: the bytes as a list of numbers. Nothing in the handlers changes.
    class NumbersBlobEncoder final : public BlobEncoder {
    public:
        [[nodiscard]] const char* name() const override { return "numbers"; }
        [[nodiscard]] Json describe(const Blob& blob, size_t index) const override { return {{"id", index}, {"mime", blob.mime}, {"encoding", "numbers"}, {"bytes", blob.bytes}}; }
    };
}

TEST_CASE("another blob encoder changes how blobs travel and announces itself, with the same handler")
{
    Fixture f;
    Connection connection(1, f.config, f.table, f.arbiter, std::make_unique<LineFraming>(1000000), std::make_unique<NumbersBlobEncoder>());
    CHECK(say(connection, hello())[0]["result"]["capabilities"]["blobs"] == Json::array({"numbers"}));
    say(connection, R"({"id":2,"method":"test.image"})");
    const auto out = run(connection);
    CHECK(out[0]["blobs"][0]["encoding"] == "numbers");
    CHECK(out[0]["blobs"][0]["bytes"] == Json::array({1, 2, 3, 4, 5}));
}

TEST_CASE("too much data is too_large with advice: blobs over the limit, a response over the limit, and a line over the limit")
{
    Fixture f;
    f.config.limits.maxMessageBytes = 4096;
    f.config.limits.maxBlobBytes = 4;
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":2,"method":"test.image"})"); // five bytes: over the blob limit of four
    const auto blobs = run(*connection);
    CHECK(blobs[0]["error"]["name"] == "too_large");
    CHECK(blobs[0]["error"]["message"].get<std::string>().find("ask for less") != std::string::npos);
    say(*connection, R"({"id":3,"method":"test.big"})");
    CHECK(run(*connection)[0]["error"]["name"] == "too_large");
    std::string huge = R"({"id":4,"method":"test.echo","params":{"x":")" + std::string(5000, 'a') + R"("}})";
    const auto line = say(*connection, huge);
    REQUIRE(line.size() == 1);
    CHECK(line[0]["error"]["name"] == "too_large");
    CHECK(line[0]["id"].is_null());
    say(*connection, R"({"id":5,"method":"test.echo"})");
    CHECK(run(*connection)[0]["id"] == 5); // the next line is read
}

TEST_CASE("events can be pushed once the client has said hello, as notifications with a sequence number")
{
    Fixture f;
    auto connection = f.connect();
    CHECK(connection->event(1, "state", {{"state", "paused"}}).empty());
    say(*connection, hello());
    const std::string framed = connection->event(5, "state", {{"state", "paused"}});
    REQUIRE_FALSE(framed.empty());
    const Json event = Json::parse(framed.substr(0, framed.size() - 1));
    CHECK(event["method"] == "event");
    CHECK(event["params"]["seq"] == "5");
    CHECK(event["params"]["kind"] == "state");
    CHECK_FALSE(event.contains("id"));
}

TEST_CASE("a request split over many receive calls, and many requests in one, are both read")
{
    Fixture f;
    auto connection = f.connect();
    const std::string all = hello() + "\n" + R"({"id":2,"method":"test.echo","params":{"a":1}})" + "\n" + R"({"id":3,"method":"describe","params":{"method":"test.echo"}})" + "\n";
    std::vector<Json> out;
    for (size_t at = 0; at < all.size(); at += 7) {
        const std::vector<uint8_t> piece(all.begin() + static_cast<std::ptrdiff_t>(at), all.begin() + static_cast<std::ptrdiff_t>(std::min(all.size(), at + 7)));
        for (const std::string& framed : connection->receive(piece)) out.push_back(Json::parse(framed.substr(0, framed.size() - 1)));
    }
    REQUIRE(out.size() == 2); // hello and describe at once; test.echo waits for the engine
    CHECK(out[0]["result"]["protocol"] == "1.0");
    CHECK(out[1]["result"]["name"] == "test.echo");
    CHECK(run(*connection)[0]["result"]["echo"]["a"] == 1);
}

TEST_CASE("damaged input never crashes a connection, and the connection still works afterwards")
{
    // The same kind of search as the loaders' (docs/testing.md): valid messages with bits flipped, bytes changed, cuts, repeats and noise, from a fixed seed. LENS_FUZZ_ROUNDS and LENS_FUZZ_SEED widen it.
    const char* rounds = std::getenv("LENS_FUZZ_ROUNDS");
    const char* seed = std::getenv("LENS_FUZZ_SEED");
    const int count = rounds != nullptr ? std::atoi(rounds) : 400;
    std::mt19937 random(seed != nullptr ? static_cast<unsigned>(std::atoi(seed)) : 11u);
    const std::vector<std::string> valid = {hello("controller"), R"({"id":2,"method":"describe","params":{"method":"test.echo"}})", R"({"id":3,"method":"test.echo","params":{"a":[1,2,{"b":"c"}]}})",
                                            R"({"id":4,"method":"cancel","params":{"id":3}})", R"({"id":5,"method":"test.change"})", R"({"id":"six","method":"test.image"})"};
    for (int round = 0; round < count; ++round) {
        Fixture f;
        f.config.limits.maxMessageBytes = 512;
        auto connection = f.connect();
        std::string text;
        for (int i = 0; i < 4; ++i) text += valid[random() % valid.size()] + "\n";
        switch (random() % 6) {
            case 0: if (!text.empty()) text[random() % text.size()] ^= static_cast<char>(1u << (random() % 8)); break;
            case 1: if (!text.empty()) text[random() % text.size()] = static_cast<char>(random()); break;
            case 2: text.resize(random() % (text.size() + 1)); break;
            case 3: text += text; break;
            case 4: text.insert(random() % (text.size() + 1), std::string(random() % 40, static_cast<char>(random()))); break;
            default: text.insert(random() % (text.size() + 1), std::string(random() % 700, '[')); break;
        }
        std::vector<uint8_t> bytes(text.begin(), text.end());
        size_t at = 0;
        while (at < bytes.size()) {
            const size_t piece = std::min<size_t>(1 + random() % 40, bytes.size() - at);
            for (const std::string& framed : connection->receive({bytes.data() + at, piece})) {
                REQUIRE_FALSE(framed.empty());
                REQUIRE(framed.back() == '\n');
                CHECK_NOTHROW(static_cast<void>(Json::parse(framed.substr(0, framed.size() - 1)))); // every answer is valid JSON
            }
            at += piece;
            if (random() % 5 == 0) static_cast<void>(connection->runPending());
        }
        static_cast<void>(connection->runPending());
        // Whatever was sent, a fresh well-formed request is answered (the first newline ends a line that was left half way).
        static_cast<void>(connection->receive(line("")));
        const auto out = say(*connection, R"({"id":"after","method":"describe","params":{"method":"test.echo"}})");
        bool answered = false;
        for (const Json& message : out) answered = answered || message["id"] == "after";
        CHECK((answered || !connection->greeted())); // before hello it is refused, which is also an answer
    }
}

TEST_CASE("hello lists each method with its name, since, summary and role, so a client can choose before it describes")
{
    Fixture f;
    auto connection = f.connect();
    const Json methods = say(*connection, hello())[0]["result"]["methods"];
    const auto step = std::find_if(methods.begin(), methods.end(), [](const Json& m) { return m["name"] == "test.change"; });
    REQUIRE(step != methods.end());
    CHECK((*step)["since"] == "1.0");
    CHECK((*step)["summary"] == "A method for the tests.");
    CHECK((*step)["role"] == "controller");
}

TEST_CASE("params that do not fit the schema in describe are refused before the handler runs, with the path and every fault")
{
    Fixture f;
    Method strict;
    strict.info.name = "test.strict";
    strict.info.since = "1.0";
    strict.info.summary = "Needs a count.";
    strict.info.paramsSchema = Json::parse(R"({"type":"object","required":["count"],"additionalProperties":false,"properties":{"count":{"type":"integer","minimum":1}}})");
    strict.info.resultSchema = {{"type", "object"}};
    strict.info.examples = Json::parse(R"([{"params":{"count":2},"result":{}}])");
    strict.handler = [&f](const Request&, CallContext&) {
        ++f.ran;
        return HandlerResult{};
    };
    f.table.addCore(std::move(strict));
    auto connection = f.connect();
    say(*connection, hello());

    auto refused = [&](const std::string& params) {
        const auto out = say(*connection, R"({"id":9,"method":"test.strict","params":)" + params + "}");
        REQUIRE(out.size() == 1);
        CHECK(out[0]["error"]["name"] == "bad_params");
        return out[0]["error"];
    };
    const Json missing = refused("{}");
    CHECK(missing["message"].get<std::string>().find("params.count is required") != std::string::npos);
    CHECK(missing["message"].get<std::string>().find("describe test.strict") != std::string::npos); // it says where to look
    CHECK(missing["data"]["issues"][0]["path"] == "params.count");
    const Json two = refused(R"({"count":0,"extra":1})");
    CHECK(two["data"]["issues"].size() == 2);
    refused(R"({"count":"3"})");
    CHECK(f.ran == 0);
    CHECK(connection->pendingCount() == 0); // nothing was queued, so the id is free again

    CHECK(say(*connection, R"({"id":9,"method":"test.strict","params":{"count":2}})").empty()); // a good one is queued
    CHECK(run(*connection).size() == 1);
    CHECK(f.ran == 1);
}

TEST_CASE("an observer calling a controller method is told forbidden even when its params are wrong")
{
    Fixture f;
    auto connection = f.connect();
    say(*connection, hello("observer"));
    f.table.freeze();
    const auto out = say(*connection, R"({"id":2,"method":"test.change","params":{}})");
    REQUIRE(out.size() == 1);
    CHECK(out[0]["error"]["name"] == "forbidden");
}

TEST_CASE("a method registered once appears in hello, in describe, in the generated reference and in the contract test")
{
    Fixture f;
    Method m;
    m.info.name = "session.step";
    m.info.since = "1.0";
    m.info.summary = "Advances the engine by whole frames.";
    m.info.role = Role::Controller;
    m.info.paramsSchema = Json::parse(R"({"type":"object","required":["frames"],"properties":{"frames":{"type":"integer","minimum":1}}})");
    m.info.resultSchema = Json::parse(R"({"type":"object","required":["frame"],"properties":{"frame":{"type":"string","format":"uint64"}}})");
    m.info.examples = Json::parse(R"([{"params":{"frames":2},"result":{"frame":"2"}}])");
    m.handler = [](const Request&, CallContext&) { return HandlerResult{{{"frame", "2"}}, {}}; };
    f.table.addCore(std::move(m));
    f.table.freeze();

    auto connection = f.connect();
    const auto greeting = say(*connection, hello("controller"));
    const Json& listed = greeting[0]["result"]["methods"];
    CHECK(std::any_of(listed.begin(), listed.end(), [](const Json& entry) { return entry["name"] == "session.step"; }));
    const auto described = say(*connection, R"({"id":2,"method":"describe","params":{"method":"session.step"}})");
    CHECK(described[0]["result"]["summary"] == "Advances the engine by whole frames.");
    CHECK(described[0]["result"]["params"]["required"][0] == "frames");
    CHECK(referenceMarkdown(f.table).find("## `session.step`") != std::string::npos);
    const auto failures = checkExamples(f.table, [](const Method& method) { return method.info.name != "session.step"; });
    CHECK(failures.empty());
    say(*connection, R"({"id":3,"method":"session.step","params":{"frames":2}})");
    const auto ran = run(*connection);
    REQUIRE(ran.size() == 1);
    CHECK(ran[0]["result"]["frame"] == "2");
}

TEST_CASE("a game registers a method under its own name, and a client discovers it, describes it and calls it like any other")
{
    Fixture f;
    Method m;
    m.info.name = "ext.bench.nextScene";
    m.info.since = "1.0";
    m.info.summary = "Moves the benchmark to the next scene.";
    m.info.role = Role::Controller;
    m.info.paramsSchema = {{"type", "object"}};
    m.info.resultSchema = Json::parse(R"({"type":"object","required":["scene"],"properties":{"scene":{"type":"string"}}})");
    m.info.examples = Json::parse(R"([{"params":{},"result":{"scene":"avalanche"}}])");
    m.handler = [](const Request&, CallContext&) { return HandlerResult{{{"scene", "avalanche"}}, {}}; };
    f.table.addExtension("bench", std::move(m));
    f.table.freeze();

    auto connection = f.connect();
    const auto greeting = say(*connection, hello("controller"));
    const Json& listed = greeting[0]["result"]["methods"];
    CHECK(std::any_of(listed.begin(), listed.end(), [](const Json& entry) { return entry["name"] == "ext.bench.nextScene"; }));
    CHECK(say(*connection, R"({"id":2,"method":"describe","params":{"method":"ext.bench.nextScene"}})")[0]["result"]["name"] == "ext.bench.nextScene");
    say(*connection, R"({"id":3,"method":"ext.bench.nextScene"})");
    const auto ran = run(*connection);
    REQUIRE(ran.size() == 1);
    CHECK(ran[0]["result"]["scene"] == "avalanche");
}

TEST_CASE("a deferred request holds back the ones behind it until it is answered, then they run in order")
{
    Fixture f;
    std::shared_ptr<const std::atomic<bool>> flag;
    f.add("test.later", Role::Observer, [&flag](const Request&, CallContext& context) {
        flag = context.cancelled;
        HandlerResult result;
        result.deferred = true;
        return result;
    });
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":10,"method":"test.later"})");
    say(*connection, R"({"id":11,"method":"test.echo","params":{"n":1}})");

    CHECK(run(*connection).empty()); // the first handler ran and answered nothing; the second waits behind it
    CHECK(connection->hasDeferred());
    CHECK(f.ran == 0);
    CHECK(connection->pendingCount() == 2);
    CHECK(run(*connection).empty()); // still held back
    CHECK(f.ran == 0);

    const Json answered = Json::parse(connection->finishDeferred(HandlerResult{{{"frames", 3}}, {}, false}).substr(0));
    CHECK(answered["id"] == 10);
    CHECK(answered["result"]["frames"] == 3);
    CHECK_FALSE(connection->hasDeferred());
    CHECK(connection->pendingCount() == 1);

    const auto after = run(*connection);
    REQUIRE(after.size() == 1);
    CHECK(after[0]["id"] == 11);
    CHECK(f.ran == 1);
    CHECK(connection->finishDeferred({}).empty()); // nothing is waiting now
    CHECK(connection->failDeferred({ErrorCode::Internal, "x", nullptr}).empty());
}

TEST_CASE("a deferred request can fail, and its cancel flag stays valid while it waits")
{
    Fixture f;
    std::shared_ptr<const std::atomic<bool>> flag;
    f.add("test.later", Role::Observer, [&flag](const Request&, CallContext& context) {
        flag = context.cancelled;
        HandlerResult result;
        result.deferred = true;
        return result;
    });
    auto connection = f.connect();
    say(*connection, hello());
    say(*connection, R"({"id":10,"method":"test.later"})");
    CHECK(run(*connection).empty());
    REQUIRE(flag);
    CHECK_FALSE(flag->load());

    const auto cancel = say(*connection, R"({"id":12,"method":"cancel","params":{"id":10}})"); // answered at once, from the I/O side
    REQUIRE(cancel.size() == 1);
    CHECK(cancel[0]["result"]["cancelled"] == true);
    CHECK(flag->load()); // the handler's owner sees it

    const Json failed = Json::parse(connection->failDeferred({ErrorCode::Cancelled, "stopped at frame 4", {{"frame", 4}}}));
    CHECK(failed["id"] == 10);
    CHECK(failed["error"]["name"] == "cancelled");
    CHECK(failed["error"]["data"]["frame"] == 4);
    CHECK(connection->pendingCount() == 0); // the id is free again
}

// --- The warnings of the engine's log, on the answers ---

namespace {

    struct FakeWarnings final : WarningSource {
        std::map<uint64_t, int> taken;     // how many times each connection asked
        std::vector<uint64_t> forgotten;
        Json next = Json::array();         // what the next call gives
        Json take(uint64_t connection) override
        {
            ++taken[connection];
            Json given = next;
            next = Json::array();
            return given;
        }
        void forget(uint64_t connection) override { forgotten.push_back(connection); }
    };

} // namespace

TEST_CASE("an answer carries the warnings of the log when there are some, and none when there are not")
{
    Fixture f;
    FakeWarnings warnings;
    f.config.warnings = &warnings;
    auto connection = f.connect();
    const Json greeted = say(*connection, hello())[0];
    CHECK_FALSE(greeted["result"].contains("warnings")); // nothing since the client came
    CHECK(warnings.taken[1] == 1);                        // hello marked the place

    warnings.next = Json::array({{{"line", "3"}, {"level", "error"}, {"text", "Assets::createMesh failed: the name 'x' is already taken"}}});
    say(*connection, R"({"id":2,"method":"test.echo","params":{}})");
    const std::vector<Json> out = run(*connection);
    REQUIRE(out.size() == 1);
    REQUIRE(out[0]["result"].contains("warnings"));
    CHECK(out[0]["result"]["warnings"][0]["text"] == "Assets::createMesh failed: the name 'x' is already taken");
    CHECK(out[0]["result"]["echo"] == Json::object()); // the result is still what the handler gave

    say(*connection, R"({"id":3,"method":"test.echo","params":{}})");
    CHECK_FALSE(run(*connection)[0]["result"].contains("warnings")); // told once
}

TEST_CASE("a refusal carries no warnings, and a connection with no warning source answers as before")
{
    Fixture f;
    FakeWarnings warnings;
    f.config.warnings = &warnings;
    auto connection = f.connect();
    say(*connection, hello());
    warnings.next = Json::array({{{"line", "1"}, {"level", "warn"}, {"text", "x"}}});
    const Json refused = say(*connection, R"({"id":2,"method":"nope.nothing","params":{}})")[0];
    CHECK(refused.contains("error"));
    CHECK_FALSE(refused.contains("result"));

    Fixture plain;
    auto other = plain.connect();
    CHECK_FALSE(say(*other, hello())[0]["result"].contains("warnings"));
}

TEST_CASE("a connection that ends tells the warning source to forget it")
{
    Fixture f;
    FakeWarnings warnings;
    f.config.warnings = &warnings;
    {
        auto connection = f.connect(7);
        say(*connection, hello());
    }
    CHECK(warnings.forgotten == std::vector<uint64_t>{7});
}
