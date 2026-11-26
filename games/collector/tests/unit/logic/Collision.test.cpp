// Tests of Collector's Collision.
#include <doctest/doctest.h>

#include "Collision.hpp"

using namespace Collector;

TEST_CASE("the ground position looks at a 3D position from above")
{
    const Lens::Vec2 ground = groundPosition({1.0f, 5.0f, -2.0f});
    CHECK(ground.x == 1.0f);
    CHECK(ground.y == -2.0f);
}

TEST_CASE("pingPong goes up and down at a constant rate")
{
    CHECK(pingPong(0.0f) == doctest::Approx(0.0f));
    CHECK(pingPong(0.25f) == doctest::Approx(0.25f));
    CHECK(pingPong(1.0f) == doctest::Approx(1.0f));
    CHECK(pingPong(1.25f) == doctest::Approx(0.75f));
    CHECK(pingPong(2.0f) == doctest::Approx(0.0f));
    CHECK(pingPong(-0.25f) == doctest::Approx(0.25f)); // negative time works too
}
