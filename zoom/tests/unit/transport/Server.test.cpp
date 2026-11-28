// Tests of the server over a real Unix socket: the socket is private to its owner and removed at the end, leftovers are replaced and live sockets never taken, a client can say hello, call a method and be
// answered once the engine's thread pumps, roles work across connections, a step holds the others back, and a client that leaves or sends garbage harms nothing.
#include <doctest/doctest.h>

#include <sys/socket.h>
#include <sys/stat.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <thread>
#include "zoom/server/methods/MethodTable.hpp"
#include "InspectClient.hpp"
#include "zoom/server/transport/Server.hpp"

using namespace Zoom;
using Json = nlohmann::json;
using namespace std::chrono_literals;

namespace {

    using TempFolder = LensTest::SocketFolder;
    using TestClient = LensTest::InspectClient;

    struct Fixture {
        TempFolder folder;
        MethodTable table;
        std::shared_ptr<const std::atomic<bool>> deferredFlag;
        uint64_t deferredConnection{0};
        std::atomic<int> ran{0};
        std::unique_ptr<Server> server;

        Fixture()
        {
            add("test.echo", Role::Observer, [this](const Request& request, CallContext&) {
                ++ran;
                return HandlerResult{{{"echo", request.params}}, {}, false};
            });
            add("test.change", Role::Controller, [this](const Request&, CallContext&) {
                ++ran;
                return HandlerResult{};
            });
            add("test.later", Role::Observer, [this](const Request&, CallContext& context) {
                deferredFlag = context.cancelled;
                deferredConnection = context.connection;
                HandlerResult result;
                result.deferred = true;
                return result;
            });
            table.freeze();
            start();
        }

        void start() { server = std::make_unique<Server>(ServerConfig{folder.socket(), {}}, table); }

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

        std::unique_ptr<TestClient> connect() { return std::make_unique<TestClient>(folder.socket()); }

        // What the engine's thread does between frames: pump until `done` or the time is up.
        template<typename Done>
        bool pumpUntil(Done done, std::chrono::milliseconds timeout = 3000ms)
        {
            const auto end = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < end) {
                server->pump();
                if (done()) return true;
                server->waitForWork(10ms);
            }
            return false;
        }

        // The answer to a request: sent, pumped, read.
        Json call(TestClient& client, const std::string& request)
        {
            client.send(request);
            std::optional<Json> answer;
            pumpUntil([&] {
                answer = client.read(20ms);
                return answer.has_value();
            });
            REQUIRE(answer.has_value());
            return *answer;
        }

        Json hello(TestClient& client, const std::string& role = "observer", const std::string& extra = "")
        {
            return call(client, R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":")" + role + "\"" + extra + "}}");
        }
    };

} // namespace

TEST_CASE("the socket is made private to its owner, and removed when the server ends")
{
    TempFolder folder;
    MethodTable table;
    table.freeze();
    {
        Server server(ServerConfig{folder.socket(), {}}, table);
        struct stat info {};
        REQUIRE(stat(folder.socket().c_str(), &info) == 0);
        CHECK(S_ISSOCK(info.st_mode));
        CHECK((info.st_mode & 0777) == 0600);
        CHECK(server.path() == folder.socket());
    }
    CHECK_FALSE(std::filesystem::exists(folder.socket()));
}

TEST_CASE("a path that cannot be used is refused with what to do")
{
    MethodTable table;
    table.freeze();
    auto why = [&](const std::string& path) {
        try {
            Server server(ServerConfig{path, {}}, table);
        } catch (const std::runtime_error& error) {
            return std::string(error.what());
        }
        return std::string();
    };
    CHECK(why("").find("needs a path") != std::string::npos);
    CHECK(why("/tmp/" + std::string(200, 'a')).find("too long") != std::string::npos);
    CHECK(why("/tmp/lens-no-such-folder-x/s").find("is the folder there") != std::string::npos);

    TempFolder folder;
    {
        std::ofstream(folder.socket()) << "not a socket";
    }
    CHECK(why(folder.socket()).find("is not a socket") != std::string::npos);
    CHECK(std::filesystem::exists(folder.socket())); // the file was not touched
}

TEST_CASE("a socket another program listens on is never taken, and a leftover that nobody listens on is replaced")
{
    Fixture f;
    MethodTable table;
    table.freeze();
    CHECK_THROWS_WITH_AS(Server(ServerConfig{f.folder.socket(), {}}, table), doctest::Contains("already listening"), std::runtime_error);
    auto client = f.connect(); // the first server still works
    CHECK(f.hello(*client)["result"]["protocol"] == "1.0");

    // A leftover: a socket file with nothing behind it (as after a crash).
    TempFolder other;
    {
        const int leftover = socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, other.socket().c_str(), sizeof(address.sun_path) - 1);
        REQUIRE(bind(leftover, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
        close(leftover); // the file stays
    }
    REQUIRE(std::filesystem::exists(other.socket()));
    CHECK_NOTHROW(Server(ServerConfig{other.socket(), {}}, table));
}

TEST_CASE("a client says hello, calls a method, and is answered when the engine's thread pumps")
{
    Fixture f;
    auto client = f.connect();
    const Json greeting = f.hello(*client);
    CHECK(greeting["result"]["role"] == "observer");
    CHECK(greeting["result"]["methods"].size() == 3);

    client->send(R"({"id":2,"method":"test.echo","params":{"n":5}})");
    CHECK_FALSE(client->read(150ms).has_value()); // nothing is answered until the engine pumps: the handler must run on its thread
    CHECK(f.ran == 0);
    std::optional<Json> answer;
    REQUIRE(f.pumpUntil([&] {
        answer = client->read(20ms);
        return answer.has_value();
    }));
    CHECK((*answer)["id"] == 2); // the one that was waiting, now that the engine's thread pumped
    CHECK((*answer)["result"]["echo"]["n"] == 5);
    CHECK(f.call(*client, R"({"id":3,"method":"test.echo","params":{"n":6}})")["result"]["echo"]["n"] == 6);
}

TEST_CASE("every request is answered in order, on the thread that pumps")
{
    Fixture f;
    auto client = f.connect();
    f.hello(*client);
    for (int id = 10; id < 15; ++id) client->send(R"({"id":)" + std::to_string(id) + R"(,"method":"test.echo","params":{"n":)" + std::to_string(id) + "}}");
    int seen = 0;
    f.pumpUntil([&] {
        while (auto answer = client->read(5ms)) {
            CHECK((*answer)["id"] == 10 + seen);
            ++seen;
        }
        return seen == 5;
    });
    CHECK(seen == 5);
    CHECK(f.ran == 5);
}

TEST_CASE("a second controller is refused across connections, and the seat is free when the first leaves")
{
    Fixture f;
    auto first = f.connect();
    CHECK(f.hello(*first, "controller")["result"]["role"] == "controller");
    auto second = f.connect();
    CHECK(f.hello(*second, "controller")["error"]["name"] == "busy");
    auto third = f.connect();
    CHECK(f.hello(*third, "controller", R"(,"orObserver":true)")["result"]["role"] == "observer");

    first->disconnect();
    REQUIRE(f.pumpUntil([&] { return f.server->connectionCount() == 2; }));
    auto fourth = f.connect();
    CHECK(f.hello(*fourth, "controller")["result"]["role"] == "controller");
}

TEST_CASE("an observer is refused a controller method over the socket")
{
    Fixture f;
    auto client = f.connect();
    f.hello(*client);
    CHECK(f.call(*client, R"({"id":2,"method":"test.change"})")["error"]["name"] == "forbidden");
    CHECK(f.ran == 0);
}

TEST_CASE("while a request is deferred, the requests of other connections wait, and run after it is answered")
{
    Fixture f;
    auto stepper = f.connect();
    auto other = f.connect();
    f.hello(*stepper);
    f.call(*other, R"({"id":1,"method":"hello","params":{"protocols":["1.0"]}})");

    stepper->send(R"({"id":2,"method":"test.later"})");
    REQUIRE(f.pumpUntil([&] { return f.deferredFlag != nullptr; }));
    other->send(R"({"id":3,"method":"test.echo","params":{"n":1}})");
    f.pumpUntil([] { return false; }, 300ms); // plenty of pumps
    CHECK(f.ran == 0);                         // it has not run: the step is open
    CHECK_FALSE(other->read(50ms).has_value());

    f.server->finishDeferred(f.deferredConnection, HandlerResult{{{"frames", 4}}, {}, false});
    const auto done = stepper->read(1000ms);
    REQUIRE(done.has_value());
    CHECK((*done)["id"] == 2);
    CHECK((*done)["result"]["frames"] == 4);
    REQUIRE(f.pumpUntil([&] { return f.ran == 1; }));
    const auto late = other->read(1000ms);
    REQUIRE(late.has_value());
    CHECK((*late)["id"] == 3);
}

TEST_CASE("a cancel reaches a deferred request while the engine is busy with it, and an event can be sent to its client")
{
    Fixture f;
    auto client = f.connect();
    f.hello(*client);
    client->send(R"({"id":2,"method":"test.later"})");
    REQUIRE(f.pumpUntil([&] { return f.deferredFlag != nullptr; }));
    client->send(R"({"id":3,"method":"cancel","params":{"id":2}})");
    const auto cancelAnswer = client->read(1000ms); // answered by the I/O thread, with no pump
    REQUIRE(cancelAnswer.has_value());
    CHECK((*cancelAnswer)["result"]["cancelled"] == true);
    CHECK(f.deferredFlag->load());

    f.server->sendEvent(f.deferredConnection, "progress", {{"done", 3}});
    const auto event = client->read(1000ms);
    REQUIRE(event.has_value());
    CHECK((*event)["method"] == "event");
    CHECK((*event)["params"]["kind"] == "progress");
    CHECK((*event)["params"]["seq"] == "1");
    f.server->failDeferred(f.deferredConnection, {ErrorCode::Cancelled, "stopped", nullptr});
    const auto failed = client->read(1000ms);
    REQUIRE(failed.has_value());
    CHECK((*failed)["error"]["name"] == "cancelled");
}

TEST_CASE("a client that leaves with a request open harms nothing, and answering it later does nothing")
{
    Fixture f;
    uint64_t connection = 0;
    {
        auto client = f.connect();
        f.hello(*client);
        client->send(R"({"id":2,"method":"test.later"})");
        REQUIRE(f.pumpUntil([&] { return f.deferredFlag != nullptr; }));
        connection = f.deferredConnection;
    } // the client is gone
    REQUIRE(f.pumpUntil([&] { return f.server->connectionCount() == 0; }));
    CHECK_NOTHROW(f.server->finishDeferred(connection, HandlerResult{}));
    CHECK_NOTHROW(f.server->failDeferred(connection, {ErrorCode::Internal, "x", nullptr}));
    CHECK_NOTHROW(f.server->sendEvent(connection, "x", Json::object()));
    auto again = f.connect(); // and the server serves the next one
    CHECK(f.hello(*again)["result"]["protocol"] == "1.0");
}

TEST_CASE("garbage on the socket gets an error and never ends the server")
{
    Fixture f;
    auto client = f.connect();
    client->sendRaw("this is not json\n");
    client->sendRaw(std::string("\xff\xfe\x00\x01\n", 5));
    client->sendRaw("[1,2,3]\n");
    client->sendRaw(std::string(100, '{') + "\n");
    for (int i = 0; i < 4; ++i) {
        const auto answer = client->read(1000ms);
        REQUIRE(answer.has_value());
        CHECK((*answer).contains("error"));
    }
    CHECK(f.hello(*client)["result"]["protocol"] == "1.0"); // the same connection still works
}

TEST_CASE("a client that does not read its answers is dropped when they pile up, and the others are served")
{
    Fixture f;
    auto stuck = f.connect();
    f.hello(*stuck);
    auto good = f.connect();
    f.hello(*good);
    // Each answer is about 100 KiB; the client never reads, so the sockets fill and the server's buffer grows past its cap.
    const std::string big = std::string(100 * 1024, 'x');
    bool dropped = false;
    for (int round = 0; round < 400 && !dropped; ++round) {
        if (!stuck->trySend(R"({"id":)" + std::to_string(100 + round) + R"(,"method":"test.echo","params":{"t":")" + big + R"("}})" + "\n")) break; // the server has dropped it
        f.server->pump();
        std::this_thread::sleep_for(2ms);
        dropped = f.server->connectionCount() == 1;
    }
    for (int wait = 0; wait < 100 && !dropped; ++wait) {
        f.server->pump();
        std::this_thread::sleep_for(10ms);
        dropped = f.server->connectionCount() == 1;
    }
    CHECK(dropped);
    CHECK(f.call(*good, R"({"id":9,"method":"test.echo","params":{"n":1}})")["result"]["echo"]["n"] == 1);
}

TEST_CASE("only so many tools may be connected at once: the next is closed at once, and a place frees when one leaves")
{
    Fixture f;
    std::vector<std::unique_ptr<TestClient>> clients;
    for (size_t i = 0; i < Server::maxConnections; ++i) {
        clients.push_back(f.connect());
        REQUIRE(f.hello(*clients.back())["result"]["protocol"] == "1.0");
    }
    CHECK(f.server->connectionCount() == Server::maxConnections);
    auto extra = f.connect();
    CHECK(extra->closed(2000ms)); // the server closed it
    CHECK(f.server->connectionCount() == Server::maxConnections);
    clients.back()->disconnect();
    clients.pop_back();
    REQUIRE(f.pumpUntil([&] { return f.server->connectionCount() == Server::maxConnections - 1; }));
    auto again = f.connect();
    CHECK(f.hello(*again)["result"]["protocol"] == "1.0");
}

TEST_CASE("the answers queued just before the server ends are still delivered, so a tool is told the engine is quitting")
{
    Fixture f;
    auto client = f.connect();
    f.hello(*client);
    client->send(R"({"id":2,"method":"test.echo","params":{"n":9}})");
    REQUIRE(f.pumpUntil([&] { return f.ran == 1; })); // the handler ran: its answer is queued
    f.server.reset();                                  // and the server ends at once
    const auto answer = client->read(2000ms);
    REQUIRE(answer.has_value());
    CHECK((*answer)["result"]["echo"]["n"] == 9);
}

TEST_CASE("many clients sending at once are all answered, each request exactly once: the pump never misses a request that was queued while it ran")
{
    Fixture f;
    constexpr int clients = 4;
    constexpr int requestsEach = 60; // more than a connection may have waiting: the extra ones are refused with busy, at once, which is an answer too
    std::vector<std::unique_ptr<TestClient>> tools;
    for (int i = 0; i < clients; ++i) {
        tools.push_back(f.connect());
        f.hello(*tools.back());
    }
    std::vector<std::thread> senders;
    for (int i = 0; i < clients; ++i) {
        senders.emplace_back([&tools, i] {
            for (int n = 0; n < requestsEach; ++n) tools[static_cast<size_t>(i)]->send(R"({"id":)" + std::to_string(100 + n) + R"(,"method":"test.echo","params":{"n":)" + std::to_string(n) + "}}");
        });
    }
    std::vector<std::set<int>> answeredIds(clients);
    int results = 0;
    int refusals = 0;
    const bool all = f.pumpUntil(
        [&] {
            for (int i = 0; i < clients; ++i) {
                while (const auto answer = tools[static_cast<size_t>(i)]->read(1ms)) {
                    CHECK(answeredIds[static_cast<size_t>(i)].insert((*answer)["id"].get<int>()).second); // never twice
                    if (answer->contains("result")) ++results;
                    else if ((*answer)["error"]["name"] == "busy") ++refusals;
                    else FAIL("an answer that is neither a result nor busy: " << answer->dump());
                }
            }
            return results + refusals == clients * requestsEach;
        },
        10000ms);
    for (std::thread& sender : senders) sender.join();
    CHECK(all); // every request was answered
    for (const auto& ids : answeredIds) CHECK(ids.size() == requestsEach);
    CHECK(f.ran == results); // and each result is a handler that ran: none ran twice, none answered without running
}
