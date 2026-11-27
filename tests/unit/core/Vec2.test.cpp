// Tests of the Vec2 type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Vec2.hpp>

using namespace Lens;

TEST_CASE("Vec2 arithmetic works component by component")
{
    const Vec2 a{3.0f, 4.0f};
    const Vec2 b{1.0f, 2.0f};

    CHECK(a + b == Vec2{4.0f, 6.0f});
    CHECK(a - b == Vec2{2.0f, 2.0f});
    CHECK(a * b == Vec2{3.0f, 8.0f});    // component-wise, not a dot product
    CHECK(a / b == Vec2{3.0f, 2.0f});
    CHECK(a * 2.0f == Vec2{6.0f, 8.0f});
    CHECK(2.0f * a == Vec2{6.0f, 8.0f});
    CHECK(a / 2.0f == Vec2{1.5f, 2.0f});
    CHECK(-a == Vec2{-3.0f, -4.0f});

    Vec2 c = a;
    c += b;
    c -= Vec2{1.0f, 1.0f};
    c *= 2.0f;
    CHECK(c == Vec2{6.0f, 10.0f});
}

TEST_CASE("Vec2 geometry helpers")
{
    CHECK(dot(Vec2{1, 2}, Vec2{3, 4}) == 11.0f);
    CHECK(cross(Vec2{1, 0}, Vec2{0, 1}) == 1.0f);            // counter-clockwise: positive
    CHECK(cross(Vec2{0, 1}, Vec2{1, 0}) == -1.0f);
    CHECK(length(Vec2{3, 4}) == doctest::Approx(5.0f));
    CHECK(lengthSquared(Vec2{3, 4}) == 25.0f);
    CHECK(distance(Vec2{1, 1}, Vec2{4, 5}) == doctest::Approx(5.0f));
    CHECK(length(normalize(Vec2{10, 0})) == doctest::Approx(1.0f));
    CHECK(normalize(Vec2{10, 0}) == Vec2{1, 0});
    CHECK(normalize(Vec2{0, 0}) == Vec2{0, 0});              // no direction: stays zero, no NaN
    CHECK(perpendicular(Vec2{1, 0}) == Vec2{0, 1});
    CHECK(min(Vec2{1, 5}, Vec2{3, 2}) == Vec2{1, 2});
    CHECK(max(Vec2{1, 5}, Vec2{3, 2}) == Vec2{3, 5});
    CHECK(clamp(Vec2{-1, 9}, Vec2{0, 0}, Vec2{5, 5}) == Vec2{0, 5});
    CHECK(lerp(Vec2{0, 0}, Vec2{10, 20}, 0.25f) == Vec2{2.5f, 5.0f});
}

TEST_CASE("Vec2 can be used at compile time, indexed and converted")
{
    constexpr Vec2 a{1.0f, 2.0f};
    constexpr Vec2 b = a * 2.0f + Vec2::unitX();
    static_assert(b.x == 3.0f && b.y == 4.0f);

    Vec2 v{7, 8};
    CHECK(v[0] == 7.0f);
    CHECK(v[1] == 8.0f);
    v[1] = 9.0f;
    CHECK(v.y == 9.0f);

    const Vec2i pixel{640, 360};
    const Vec2 asFloat{pixel};
    CHECK(asFloat == Vec2{640.0f, 360.0f});
    CHECK(Vec2i{7, 3} / 2 == Vec2i{3, 1});                    // integer division, as in C++
    CHECK(Vec2{5.0f} == Vec2{5.0f, 5.0f});

    const Point p{1, 2}; // Point is just Vec2
    static_assert(std::is_same_v<Point, Vec2>);
    CHECK(p == Vec2{1, 2});
}
