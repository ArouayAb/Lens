// Tests of MemoryBudgetWatch: one warning when the memory passes 90% of the budget, none until it has fallen under 80%, none without a budget.
#include <doctest/doctest.h>

#include "engine/stats/MemoryBudgetWatch.hpp"

using namespace Lens::Internal;

TEST_CASE("memory well under the budget does not warn, and an unknown budget never does")
{
    MemoryBudgetWatch watch;
    CHECK_FALSE(watch.update(10, 100));
    CHECK_FALSE(watch.update(90, 100)); // exactly 90% is not over it
    CHECK_FALSE(watch.update(1ull << 40, 0));
}

TEST_CASE("it warns once when the budget is passed, and again only after the use has fallen under 80%")
{
    MemoryBudgetWatch watch;
    CHECK(watch.update(95, 100));
    CHECK_FALSE(watch.update(96, 100)); // still over: said already
    CHECK_FALSE(watch.update(85, 100)); // down, but not under 80%
    CHECK_FALSE(watch.update(95, 100)); // so over again is not news
    CHECK_FALSE(watch.update(70, 100)); // under 80%: ready
    CHECK(watch.update(91, 100));
}
