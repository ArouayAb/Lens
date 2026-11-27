// Tests of Collector's Random.
#include <doctest/doctest.h>

#include "Random.hpp"

#include "logic/Random.hpp"

using namespace Collector;

TEST_CASE("the same seed gives the same numbers, another seed other numbers")
{
    Random a(42);
    Random b(42);
    Random c(43);
    bool differs = false;
    for (int i = 0; i < 20; ++i) {
        const uint32_t value = a.next();
        CHECK(value == b.next());
        differs = differs || value != c.next();
    }
    CHECK(differs);
}

TEST_CASE("random ranges stay inside their bounds")
{
    Random random(7);
    for (int i = 0; i < 1000; ++i) {
        const float value = random.range(-3.0f, 5.0f);
        CHECK(value >= -3.0f);
        CHECK(value < 5.0f);
    }
}

TEST_CASE("a zero seed still works")
{
    Random random(0);
    CHECK(random.next() != 0);
}
