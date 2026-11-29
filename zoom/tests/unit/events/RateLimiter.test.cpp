// Tests of RateLimiter: a burst goes through, a flood after it is a trickle, what was refused is counted, and the clock may stand still or go back.
#include <doctest/doctest.h>

#include "zoom/server/events/RateLimiter.hpp"

using namespace Zoom;

TEST_CASE("a burst goes through, and the thing after it is refused until time has passed")
{
    RateLimiter limiter(10.0, 5.0);
    for (int i = 0; i < 5; ++i) CHECK(limiter.allow(0.0));
    CHECK_FALSE(limiter.allow(0.0));
    CHECK_FALSE(limiter.allow(0.05)); // half a thing's worth of time
    CHECK(limiter.allow(0.1));        // one thing's worth: 10 a second
    CHECK_FALSE(limiter.allow(0.1));
}

TEST_CASE("a flood becomes a trickle of the rate asked for, and the bucket never holds more than the burst")
{
    RateLimiter limiter(20.0, 50.0);
    int through = 0;
    for (int i = 0; i < 10000; ++i) through += limiter.allow(static_cast<double>(i) * 0.0001) ? 1 : 0; // 10000 things in one second
    CHECK(through >= 50 + 19);  // the burst, and about 20 for the second
    CHECK(through <= 50 + 21);
    // After a long quiet the burst is back, and no more than the burst.
    int after = 0;
    for (int i = 0; i < 200; ++i) after += limiter.allow(1000.0) ? 1 : 0;
    CHECK(after == 50);
}

TEST_CASE("what was refused is counted and the count is given once")
{
    RateLimiter limiter(1.0, 2.0);
    static_cast<void>(limiter.allow(0.0));
    static_cast<void>(limiter.allow(0.0));
    CHECK(limiter.takeRefused() == 0);
    static_cast<void>(limiter.allow(0.0));
    static_cast<void>(limiter.allow(0.0));
    static_cast<void>(limiter.allow(0.0));
    CHECK(limiter.takeRefused() == 3);
    CHECK(limiter.takeRefused() == 0);
}

TEST_CASE("a clock that stands still or goes back refills nothing and breaks nothing")
{
    RateLimiter limiter(10.0, 1.0);
    CHECK(limiter.allow(5.0));
    CHECK_FALSE(limiter.allow(5.0));
    CHECK_FALSE(limiter.allow(1.0)); // back in time
    CHECK_FALSE(limiter.allow(5.05));
    CHECK(limiter.allow(5.2));       // the time since the last high point, not since the step back
}
