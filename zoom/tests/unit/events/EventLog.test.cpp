// Tests of EventLog: the lines of the log and the events made of them (rate-limited, with the count of what was left out), and the warnings that answers carry, by connection.
#include <doctest/doctest.h>

#include "zoom/server/events/EventLog.hpp"

using namespace Zoom;
using Json = nlohmann::json;

TEST_CASE("a line of the log is kept in the ring of lines and becomes a log event with its level and text")
{
    EventLog log;
    log.logLine("error", "Assets::createMesh failed: the name 'ground' is already taken", 0.0);
    const EventRing::Page lines = log.lines().read(0, 10);
    REQUIRE(lines.events.size() == 1);
    CHECK(lines.events[0].data["text"] == "Assets::createMesh failed: the name 'ground' is already taken");
    const EventRing::Page events = log.events().read(0, 10);
    REQUIRE(events.events.size() == 1);
    CHECK(events.events[0].kind == "log");
    CHECK(events.events[0].data["level"] == "error");
    CHECK(events.events[0].data["line"] == "1"); // the number of the line in the ring of lines
    CHECK_FALSE(events.events[0].data.contains("suppressed"));
}

TEST_CASE("a flood of lines is rate-limited as events, every line is still in the ring, and the next event says how many were left out")
{
    EventLog log;
    for (int i = 0; i < 1000; ++i) log.logLine("warn", "flood " + std::to_string(i), 0.0); // all at one instant
    CHECK(log.events().count() == static_cast<size_t>(EventLog::logEventBurst));
    CHECK(log.lines().count() == 1000);
    log.logLine("warn", "later", 10.0); // time has passed: one goes through, and says how many it follows
    const EventRing::Page page = log.events().read(0, 1000);
    const Event& last = page.events.back();
    CHECK(last.data["text"] == "later");
    CHECK(last.data["suppressed"] == 1000 - static_cast<int>(EventLog::logEventBurst));
}

TEST_CASE("a line that is too long is cut")
{
    EventLog log;
    log.logLine("warn", std::string(EventLog::maxLineLength * 2, 'x'), 0.0);
    const std::string text = log.lines().read(0, 1).events[0].data["text"];
    CHECK(text.size() <= EventLog::maxLineLength + 3);
    CHECK(text.substr(text.size() - 3) == "...");
}

TEST_CASE("the first call for a connection only marks the place, and the warnings after it come once each")
{
    EventLog log;
    log.logLine("warn", "before the client came", 0.0);
    CHECK(log.take(7).empty()); // the first answer (hello): nothing from before
    CHECK(log.take(7).empty());
    log.logLine("warn", "one", 1.0);
    log.logLine("error", "two", 1.0);
    const Json warnings = log.take(7);
    REQUIRE(warnings.size() == 2);
    CHECK(warnings[0]["text"] == "one");
    CHECK(warnings[1]["level"] == "error");
    CHECK(log.take(7).empty());   // each is told once
}

TEST_CASE("every connection has its own place, and a connection that is gone is forgotten and starts again at hello")
{
    EventLog log;
    static_cast<void>(log.take(1));
    static_cast<void>(log.take(2));
    log.logLine("warn", "x", 0.0);
    CHECK(log.take(1).size() == 1);
    CHECK(log.take(2).size() == 1);
    log.forget(1);
    CHECK(log.take(1).empty()); // a new connection with the same number: from now
    log.logLine("warn", "y", 1.0);
    CHECK(log.take(1).size() == 1);
}

TEST_CASE("an answer carries at most maxWarnings, and the rest come with the next one")
{
    EventLog log;
    static_cast<void>(log.take(1));
    for (size_t i = 0; i < EventLog::maxWarnings + 5; ++i) log.logLine("warn", "w" + std::to_string(i), 0.0);
    CHECK(log.take(1).size() == EventLog::maxWarnings);
    CHECK(log.take(1).size() == 5);
    CHECK(log.take(1).empty());
}

TEST_CASE("the places kept for connections have a limit: the oldest goes when there are too many that never said goodbye")
{
    EventLog log;
    for (uint64_t connection = 1; connection <= EventLog::maxCursors + 10; ++connection) static_cast<void>(log.take(connection));
    log.logLine("warn", "x", 0.0);
    CHECK(log.take(EventLog::maxCursors + 10).size() == 1); // the newest connection still has its place
}
