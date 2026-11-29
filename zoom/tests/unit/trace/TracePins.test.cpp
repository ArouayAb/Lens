// Tests of TracePins: the topics a client turned on are given back when it is gone, only its own, once, and not while it is still connected.
#include <doctest/doctest.h>

#include <set>
#include "zoom/server/trace/TracePins.hpp"

using namespace Zoom;

namespace {

    struct Recording final : TraceHost {
        std::vector<std::vector<std::string>> releases;
        std::vector<TraceTopic> topics() const override { return {}; }
        std::vector<std::string> enable(const std::vector<std::string>&, const std::string&) override { return {}; }
        void release(const std::vector<std::string>& names) override { releases.push_back(names); }
        TraceAnswer query(const TraceQuery&) const override { return {}; }
    };

} // namespace

TEST_CASE("a client that is gone gives back what it turned on, once, and what it turned off again is not given back")
{
    TracePins pins;
    Recording host;
    pins.chose(7, {"lights.kept", "cull.drawn", "frame.time"}, false);
    pins.chose(7, {"frame.time"}, true); // turned back to Auto by the client itself
    CHECK(pins.count() == 2);

    pins.releaseGone(host, [](uint64_t) { return true; }); // still connected
    CHECK(host.releases.empty());
    CHECK(pins.count() == 2);

    pins.releaseGone(host, [](uint64_t) { return false; });
    REQUIRE(host.releases.size() == 1);
    CHECK(host.releases[0] == std::vector<std::string>{"cull.drawn", "lights.kept"});
    CHECK(pins.count() == 0);

    pins.releaseGone(host, [](uint64_t) { return false; });
    CHECK(host.releases.size() == 1); // nothing left to give back
}

TEST_CASE("only the connection that went away gives back its topics")
{
    TracePins pins;
    Recording host;
    pins.chose(1, {"a"}, false);
    pins.chose(2, {"b"}, false);
    pins.releaseGone(host, [](uint64_t connection) { return connection == 2; });
    REQUIRE(host.releases.size() == 1);
    CHECK(host.releases[0] == std::vector<std::string>{"a"});
    CHECK(pins.count() == 1);
}

TEST_CASE("a connection that turned everything back to Auto has nothing to give back")
{
    TracePins pins;
    Recording host;
    pins.chose(3, {"a"}, false);
    pins.chose(3, {"a"}, true);
    CHECK(pins.count() == 0);
    pins.releaseGone(host, [](uint64_t) { return false; });
    CHECK(host.releases.empty());
}
