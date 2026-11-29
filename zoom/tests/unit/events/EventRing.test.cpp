// Tests of EventRing: numbers that are never used twice, the cap in bytes and in number that overwrites the oldest, reading after a cursor, what is lost, and use from several threads.
#include <doctest/doctest.h>

#include <set>
#include <thread>
#include <vector>
#include "zoom/server/events/EventRing.hpp"

using namespace Zoom;
using Json = nlohmann::json;

TEST_CASE("events get the numbers 1, 2, 3 in the order they come, and a read gives what is after a cursor, oldest first")
{
    EventRing ring(1 << 20, 100);
    CHECK(ring.newest() == 0);
    CHECK(ring.append("state", {{"state", "paused"}}) == 1);
    CHECK(ring.append("hitch", {{"ms", 40}}) == 2);
    CHECK(ring.append("log", {{"text", "x"}}) == 3);
    const EventRing::Page all = ring.read(0, 10);
    REQUIRE(all.events.size() == 3);
    CHECK(all.events[0].kind == "state");
    CHECK(all.events[2].seq == 3);
    CHECK(all.next == 3);
    CHECK(all.first == 1);
    CHECK_FALSE(all.lost);
    const EventRing::Page after = ring.read(2, 10);
    REQUIRE(after.events.size() == 1);
    CHECK(after.events[0].kind == "log");
    CHECK(ring.read(3, 10).events.empty());
    CHECK(ring.read(3, 10).next == 3); // nothing new: the cursor stays
}

TEST_CASE("a read gives at most max, and the cursor to ask for the rest")
{
    EventRing ring(1 << 20, 100);
    for (int i = 0; i < 10; ++i) ring.append("e", {{"i", i}});
    const EventRing::Page first = ring.read(0, 4);
    REQUIRE(first.events.size() == 4);
    CHECK(first.next == 4);
    const EventRing::Page second = ring.read(first.next, 4);
    CHECK(second.events.front().seq == 5);
    CHECK(second.next == 8);
    CHECK(ring.read(8, 4).events.size() == 2);
}

TEST_CASE("when the ring is full the oldest are overwritten, the numbers are not reused, and a client that missed some is told")
{
    EventRing ring(1 << 20, 5);
    for (int i = 0; i < 12; ++i) ring.append("e", {{"i", i}});
    CHECK(ring.count() == 5);
    const EventRing::Page page = ring.read(0, 100);
    CHECK(page.first == 8);
    CHECK(page.events.front().seq == 8);
    CHECK(ring.newest() == 12);
    CHECK_FALSE(page.lost);                   // from the oldest kept: nothing was asked that is gone
    CHECK(ring.read(3, 100).lost);            // 4 to 7 are gone
    CHECK_FALSE(ring.read(7, 100).lost);      // 8 is the next and it is there
    CHECK(ring.read(7, 100).events.size() == 5);
    CHECK(ring.append("e", {}) == 13);         // never reused
}

TEST_CASE("the cap in bytes keeps the ring from growing over a long run, and the newest event always stays")
{
    EventRing ring(2000, 100000);
    for (int i = 0; i < 5000; ++i) {
        ring.append("log", {{"text", std::string(100, 'x')}});
        REQUIRE(ring.bytes() <= 2000 + 200); // never more than the cap and the one that was just added
    }
    CHECK(ring.count() > 5);
    CHECK(ring.count() < 30);
    CHECK(ring.newest() == 5000);
    EventRing tiny(10, 100); // smaller than one event: the newest is still kept
    tiny.append("big", {{"text", std::string(100, 'y')}});
    CHECK(tiny.count() == 1);
}

TEST_CASE("an event whose data is over the limit is kept without it, and says so")
{
    EventRing ring(1 << 20, 100);
    ring.append("big", {{"text", std::string(EventRing::maxEventBytes + 10, 'z')}});
    const Event event = ring.read(0, 1).events.front();
    CHECK(event.data["truncated"] == true);
    CHECK(event.data["bytes"].get<size_t>() > EventRing::maxEventBytes);
    CHECK(ring.bytes() < 200);
}

TEST_CASE("a number reserved and not kept is a gap, never a repeat")
{
    EventRing ring(1 << 20, 100);
    ring.append("a", {});
    CHECK(ring.reserve() == 2);
    CHECK(ring.append("b", {}) == 3);
    const EventRing::Page page = ring.read(0, 10);
    REQUIRE(page.events.size() == 2);
    CHECK(page.events[1].seq == 3);
    CHECK_FALSE(ring.read(1, 10).lost); // asking after 1: the 2 was never an event kept, so it is not a loss that could be told apart; 3 is there
}

TEST_CASE("several threads may write at once: every number is used once")
{
    EventRing ring(1 << 22, 100000);
    std::vector<std::thread> writers;
    for (int t = 0; t < 4; ++t) writers.emplace_back([&] { for (int i = 0; i < 500; ++i) ring.append("e", {{"i", i}}); });
    for (std::thread& writer : writers) writer.join();
    const EventRing::Page page = ring.read(0, 100000);
    REQUIRE(page.events.size() == 2000);
    std::set<uint64_t> seen;
    for (const Event& event : page.events) seen.insert(event.seq);
    CHECK(seen.size() == 2000);
    CHECK(*seen.begin() == 1);
    CHECK(*seen.rbegin() == 2000);
}

TEST_CASE("a loss is told only when an event was really overwritten: numbers that were only reserved are not a loss")
{
    EventRing ring(1 << 20, 3);
    ring.append("e", {});          // 1
    static_cast<void>(ring.reserve()); // 2: a trace event that was sent and not kept
    static_cast<void>(ring.reserve()); // 3
    ring.append("e", {});          // 4
    ring.append("e", {});          // 5
    ring.append("e", {});          // 6: the ring holds 3: event 1 is overwritten
    CHECK(ring.read(0, 10).events.front().seq == 4);
    CHECK_FALSE(ring.read(2, 10).lost); // 2 and 3 were never events: nothing that came after 2 is gone
    CHECK_FALSE(ring.read(1, 10).lost); // what came after 1 is all there
    CHECK(ring.read(0, 10).events.size() == 3);
    ring.append("e", {});          // 7: event 4 is overwritten now
    CHECK(ring.read(2, 10).lost);
    CHECK(ring.read(3, 10).lost);
    CHECK_FALSE(ring.read(4, 10).lost);
}

TEST_CASE("newest is the number of the last event kept, read with no lock")
{
    EventRing ring(1 << 20, 10);
    CHECK(ring.newest() == 0);
    ring.append("e", {});
    static_cast<void>(ring.reserve());
    CHECK(ring.newest() == 1); // a reserved number is not an event kept
    ring.append("e", {});
    CHECK(ring.newest() == 3);
}
