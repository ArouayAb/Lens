// Tests of the Vec3 type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Vec3.hpp>

using namespace Lens;

TEST_CASE("Vec3 cross product is right-handed and helpers behave")
{
    CHECK(cross(Vec3::unitX(), Vec3::unitY()) == Vec3::unitZ());
    CHECK(cross(Vec3::unitY(), Vec3::unitZ()) == Vec3::unitX());
    CHECK(cross(Vec3::unitY(), Vec3::unitX()) == -Vec3::unitZ());
    CHECK(dot(Vec3{1, 2, 3}, Vec3{4, 5, 6}) == 32.0f);
    CHECK(length(Vec3{2, 3, 6}) == doctest::Approx(7.0f));
    CHECK(distance(Vec3{1, 1, 1}, Vec3{1, 1, 4}) == doctest::Approx(3.0f));
    CHECK(normalize(Vec3{0, 0, 0}) == Vec3{});
    CHECK(Vec3{1, 2, 3} * Vec3{2, 2, 2} == Vec3{2, 4, 6});
    CHECK(Vec3{1, 2, 3}.xy() == Vec2{1, 2});
    CHECK(Vec3{Vec2{1, 2}, 3.0f} == Vec3{1, 2, 3});
    CHECK(reflect(Vec3{1, -1, 0}, Vec3::unitY()) == Vec3{1, 1, 0}); // bounces off a floor
    CHECK(approxEqual(Vec3{1, 2, 3}, Vec3{1, 2, 3.000001f}));
}
