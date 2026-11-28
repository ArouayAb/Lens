// Tests of Clock: measures time for the frame loop.
#include <doctest/doctest.h>

#include "platform/system/Clock.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the clock reports no time for the first tick and then increasing time")
{
    Clock clock;
    CHECK(clock.tick() == 0.0);
    const double first = clock.elapsed();
    CHECK(clock.tick() >= 0.0);
    CHECK(clock.elapsed() >= first);
}
