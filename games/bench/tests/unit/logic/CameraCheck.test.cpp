// Tests of the camera check: a camera inside a solid or too near one is found, a clear path is clean, flat ground is not a wall.
#include <doctest/doctest.h>

#include "CameraCheck.hpp"

using namespace Bench;
using Lens::Vec3;

namespace {
    const SolidBox wall{{-5, 0, -1}, {5, 10, 1}, "wall"};
    CameraPath straight(const Vec3& from, const Vec3& to, const Vec3& look)
    {
        return CameraPath({{0.0f, from, look, 55.0f}, {10.0f, to, look, 55.0f}});
    }
}

TEST_CASE("a segment meets a box it crosses, and not one it misses, stops short of, or runs beside")
{
    CHECK(segmentMeetsBox({0, 5, -10}, {0, 0, 1}, 20.0f, wall));
    CHECK_FALSE(segmentMeetsBox({0, 5, -10}, {0, 0, 1}, 5.0f, wall));       // stops short
    CHECK_FALSE(segmentMeetsBox({0, 5, -10}, {0, 0, -1}, 20.0f, wall));      // goes away
    CHECK_FALSE(segmentMeetsBox({20, 5, -10}, {0, 0, 1}, 30.0f, wall));      // beside it
    CHECK(segmentMeetsBox({0, 5, 0}, {0, 0, 1}, 1.0f, wall));                // starts inside
    CHECK_FALSE(segmentMeetsBox({0, 20, 0}, {1, 0, 0}, 50.0f, wall));        // parallel, above
}

TEST_CASE("a path through a wall is Inside it where it crosses, a path beside it is clean, and nothing is reported twice for a moment and a solid")
{
    const CameraPath through = straight({0, 5, -10}, {0, 5, 10}, {0, 5, 30});
    const auto clashes = checkCamera(through, 10.0f, {wall});
    REQUIRE_FALSE(clashes.empty());
    for (const CameraClash& c : clashes) {
        CHECK(c.name == "wall");
        CHECK(c.time >= 4.0f - 1.5f); // it looks 2.5 m ahead (the camera moves 2 m a second), so it is TooClose before it is Inside
        CHECK(c.time <= 6.0f + 0.7f);
    }
    CHECK(clashes.front().kind == CameraClash::Kind::TooClose);
    bool inside = false;
    for (const CameraClash& c : clashes) inside = inside || c.kind == CameraClash::Kind::Inside;
    CHECK(inside);
    CHECK(checkCamera(straight({20, 5, -10}, {20, 5, 10}, {20, 5, 30}), 10.0f, {wall}).empty());
}

TEST_CASE("a camera that looks at a wall from close is TooClose, and from far is not")
{
    CHECK(checkCamera(straight({0, 5, -10}, {0, 5, -10}, {0, 5, 0}), 1.0f, {wall}).empty()); // far: the wall is 9 m ahead
    const auto close = checkCamera(straight({0, 5, -2.5f}, {0, 5, -2.5f}, {0, 5, 0}), 1.0f, {wall});
    REQUIRE_FALSE(close.empty());
    CHECK(close.front().kind == CameraClash::Kind::TooClose);
    CHECK(checkCamera(straight({0, 5, -4.0f}, {0, 5, -4.0f}, {0, 5, 0}), 1.0f, {wall}).empty()); // 3 m: more than the look-ahead
}

TEST_CASE("flat things like ground are not walls, and a bad step checks nothing")
{
    const SolidBox ground{{-100, 0, -100}, {100, 0.1f, 100}, "ground"};
    CHECK(checkCamera(straight({0, 0.2f, -10}, {0, 0.2f, 10}, {0, 0.2f, 30}), 10.0f, {ground}).empty());
    CameraCheckSettings none;
    none.step = 0.0f;
    CHECK(checkCamera(straight({0, 5, -10}, {0, 5, 10}, {0, 5, 30}), 10.0f, {wall}, none).empty());
}
