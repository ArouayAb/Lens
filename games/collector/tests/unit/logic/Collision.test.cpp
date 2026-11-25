// Tests of Collector's Collision.
#include <doctest/doctest.h>

#include "Collision.hpp"

using namespace Collector;

TEST_CASE("circles overlap when their centres are closer than the sum of their radii")
{
    const Circle a{{0.0f, 0.0f}, 1.0f};
    CHECK(overlaps(a, Circle{{1.5f, 0.0f}, 1.0f}));
    CHECK(overlaps(a, Circle{{2.0f, 0.0f}, 1.0f})); // touching counts
    CHECK_FALSE(overlaps(a, Circle{{2.1f, 0.0f}, 1.0f}));
    CHECK_FALSE(overlaps(a, Circle{{3.0f, 4.0f}, 1.0f}));
}

TEST_CASE("the ground position looks at a 3D position from above")
{
    const Lens::Vec2 ground = groundPosition({1.0f, 5.0f, -2.0f});
    CHECK(ground.x == 1.0f);
    CHECK(ground.y == -2.0f);
}

TEST_CASE("clamping keeps a circle's edge inside the arena")
{
    const Lens::Vec2 inside = clampToArena({0.5f, -0.5f}, 9.0f, 0.4f);
    CHECK(inside.x == doctest::Approx(0.5f));

    const Lens::Vec2 outside = clampToArena({20.0f, -20.0f}, 9.0f, 0.4f);
    CHECK(outside.x == doctest::Approx(8.6f));
    CHECK(outside.y == doctest::Approx(-8.6f));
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
