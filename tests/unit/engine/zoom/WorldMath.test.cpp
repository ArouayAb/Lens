// Tests of the box maths of the world queries: a box moved by a matrix, the distance of a point to a box, boxes that touch, and where a ray first hits a box.
#include <doctest/doctest.h>

#if LENS_INSPECT

#include <cmath>
#include <lens/scene/Components.hpp>
#include "engine/zoom/WorldMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {
    const WorldBox unit{{-1, -1, -1}, {1, 1, 1}};
}

TEST_CASE("a box moved and scaled is held by the box of its corners, and a turned box by a bigger one")
{
    const Transform shifted{{10, 0, 0}, Quat{}, {2, 1, 1}};
    const WorldBox moved = transformedBox(unit, shifted.matrix());
    CHECK(moved.min == Vec3{8, -1, -1});
    CHECK(moved.max == Vec3{12, 1, 1});
    const Transform turned{{0, 0, 0}, Quat::fromEuler(Angle::degrees(0), Angle::degrees(45), Angle::degrees(0)), {1, 1, 1}};
    const WorldBox held = transformedBox(unit, turned.matrix());
    CHECK(held.max.x == doctest::Approx(std::sqrt(2.0f)).epsilon(0.001));
    CHECK(held.max.y == doctest::Approx(1.0f));
}

TEST_CASE("the distance to a box is 0 inside and on it, and straight or diagonal outside")
{
    CHECK(distanceToBox({0, 0, 0}, unit) == 0.0f);
    CHECK(distanceToBox({1, 1, 1}, unit) == 0.0f);
    CHECK(distanceToBox({4, 0, 0}, unit) == doctest::Approx(3.0f));
    CHECK(distanceToBox({4, 5, 0}, unit) == doctest::Approx(5.0f)); // 3 and 4 beyond the corner's sides
}

TEST_CASE("boxes touch when they overlap or share a face, and do not when there is a gap on any axis")
{
    CHECK(boxesTouch(unit, {{0, 0, 0}, {2, 2, 2}}));
    CHECK(boxesTouch(unit, {{1, -1, -1}, {2, 1, 1}}));    // a shared face
    CHECK_FALSE(boxesTouch(unit, {{1.01f, -1, -1}, {2, 1, 1}}));
    CHECK_FALSE(boxesTouch(unit, {{-1, -1, 3}, {1, 1, 4}}));
}

TEST_CASE("a ray hits the near face, starts inside as 0, misses beside, and does not see a box behind it")
{
    CHECK(rayHitsBox({0, 0, 5}, {0, 0, -1}, unit).value() == doctest::Approx(4.0f));
    CHECK(rayHitsBox({0, 0, 5}, {0, 0, -2}, unit).value() == doctest::Approx(2.0f)); // the direction need not be a unit vector: the distance is in its lengths
    CHECK(rayHitsBox({0, 0, 0}, {0, 0, -1}, unit).value() == 0.0f);
    CHECK_FALSE(rayHitsBox({3, 0, 5}, {0, 0, -1}, unit).has_value());
    CHECK_FALSE(rayHitsBox({0, 0, 5}, {0, 0, 1}, unit).has_value());
    CHECK_FALSE(rayHitsBox({0, 0, 5}, {1, 0, 0}, unit).has_value()); // parallel to the front and outside it in z
    CHECK(rayHitsBox({-5, 0, 0}, {1, 0, 0}, unit).value() == doctest::Approx(4.0f));
}

#endif
