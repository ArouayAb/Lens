// Tests of TraceSubscriptions: who is told, what, and when: only the frames after the subscription, each once, nothing for a frame with nothing, and not after the subscription ends.
#include <doctest/doctest.h>

#include <set>
#include "zoom/server/trace/TraceSubscriptions.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    // A host with a store of frames: each frame has some records of topic "t".
    struct FakeHost final : TraceHost {
        std::vector<std::pair<uint64_t, int>> frames; // frame number, how many records
        std::vector<TraceTopic> topics() const override { return {}; }
        std::vector<std::string> enable(const std::vector<std::string>&, const std::string&) override { return {}; }
        void release(const std::vector<std::string>&) override {}
        TraceAnswer query(const TraceQuery& query) const override
        {
            TraceAnswer answer;
            if (frames.empty()) return answer;
            answer.firstFrame = frames.front().first;
            answer.lastFrame = frames.back().first;
            for (const auto& [frame, count] : frames) {
                if ((query.from && frame < *query.from) || (query.to && frame > *query.to)) continue;
                for (int i = 0; i < count; ++i) {
                    if (answer.records.size() >= query.limit) {
                        answer.truncated = true;
                        return answer;
                    }
                    answer.records.push_back({{"frame", std::to_string(frame)}, {"topic", "t"}, {"data", {{"i", i}}}});
                }
            }
            return answer;
        }
    };

    struct Event {
        uint64_t connection;
        std::string kind;
        Json params;
    };

    struct Fixture {
        FakeHost host;
        TraceSubscriptions subscriptions;
        std::vector<Event> events;
        std::set<uint64_t> gone; // connections that have left
        void publish() { subscriptions.publish(host, [this](uint64_t connection, const std::string& kind, const Json& params) {
            if (gone.count(connection) != 0) return false;
            events.push_back({connection, kind, params});
            return true;
        }); }
        void subscribe(uint64_t connection, std::vector<std::string> topics = {"t"})
        {
            TraceQuery query;
            query.topics = std::move(topics);
            REQUIRE(subscriptions.subscribe(connection, query, host));
        }
    };

} // namespace

TEST_CASE("a subscriber is told of the frames after its subscription, not of the ones that were already there")
{
    Fixture f;
    f.host.frames = {{1, 2}, {2, 2}};
    f.subscribe(9);
    f.publish();
    CHECK(f.events.empty());
    f.host.frames.push_back({3, 1});
    f.publish();
    REQUIRE(f.events.size() == 1);
    CHECK(f.events[0].connection == 9);
    CHECK(f.events[0].kind == "trace");
    CHECK(f.events[0].params["lastFrame"] == "3");
    CHECK(f.events[0].params["records"].size() == 1);
}

TEST_CASE("each frame is told once, several frames that came together are told together, and a frame with nothing to say is not an event")
{
    Fixture f;
    f.subscribe(9);
    f.host.frames = {{1, 1}, {2, 0}, {3, 2}};
    f.publish();
    REQUIRE(f.events.size() == 1);
    CHECK(f.events[0].params["records"].size() == 3);
    f.publish(); // nothing new
    CHECK(f.events.size() == 1);
    f.host.frames.push_back({4, 0});
    f.publish();
    CHECK(f.events.size() == 1);
}

TEST_CASE("an event holds at most maxEventRecords records and says there were more")
{
    Fixture f;
    f.subscribe(9);
    f.host.frames = {{1, static_cast<int>(TraceSubscriptions::maxEventRecords) + 50}};
    f.publish();
    REQUIRE(f.events.size() == 1);
    CHECK(f.events[0].params["records"].size() == TraceSubscriptions::maxEventRecords);
    CHECK(f.events[0].params["truncated"] == true);
}

TEST_CASE("every subscriber has its own subscription, and ending one leaves the other")
{
    Fixture f;
    f.subscribe(1);
    f.subscribe(2);
    f.host.frames = {{1, 1}};
    f.publish();
    CHECK(f.events.size() == 2);
    f.subscribe(1, {}); // no topic: ends it
    f.host.frames.push_back({2, 1});
    f.publish();
    REQUIRE(f.events.size() == 3);
    CHECK(f.events.back().connection == 2);
    CHECK_FALSE(f.subscriptions.has(1));
}

TEST_CASE("a subscription asked for again starts from now, and one over the limit is refused")
{
    Fixture f;
    f.subscribe(1);
    f.host.frames = {{1, 1}};
    f.subscribe(1); // again: what is already there is not told
    f.publish();
    CHECK(f.events.empty());
    for (uint64_t connection = 2; connection <= TraceSubscriptions::maxSubscribers; ++connection) f.subscribe(connection);
    TraceQuery query;
    query.topics = {"t"};
    CHECK_FALSE(f.subscriptions.subscribe(100, query, f.host));
    CHECK(f.subscriptions.subscribe(1, query, f.host)); // an existing one may be replaced when the table is full
}

TEST_CASE("a subscriber whose connection has gone is dropped at its next event, so a client that never ended does not keep a place")
{
    Fixture f;
    f.subscribe(1);
    f.subscribe(2);
    f.gone.insert(1);
    f.host.frames = {{1, 1}};
    f.publish();
    CHECK_FALSE(f.subscriptions.has(1));
    CHECK(f.subscriptions.has(2));
    CHECK(f.events.size() == 1);
    // The places are free again: as many new subscribers as the limit can come in.
    for (uint64_t connection = 100; connection < 100 + TraceSubscriptions::maxSubscribers - 1; ++connection) f.subscribe(connection);
    CHECK(f.subscriptions.count() == TraceSubscriptions::maxSubscribers);
}
