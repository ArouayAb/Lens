// Tests of the guards' routes: loops that stay in the area, positions along them that repeat, and the counts per preset.
#include <doctest/doctest.h>

#include <cmath>
#include "Routes.hpp"

using namespace Bench;

namespace {
    float distanceBetween(const Lens::Vec3& a, const Lens::Vec3& b)
    {
        const Lens::Vec3 d = a - b;
        return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    }
}

TEST_CASE("a route is a loop of the points asked for, inside the area, at the area's height")
{
    std::mt19937 random(3);
    const PatrolArea area{-50.0f, -140.0f, 50.0f, -50.0f, 2.0f};
    for (int i = 0; i < 50; ++i) {
        const Route route = makeRoute(area, 6, 15.0f, random);
        REQUIRE(route.points.size() == 6);
        CHECK(route.length > 0.0f);
        for (const Lens::Vec3& p : route.points) {
            CHECK(p.x >= area.x0);
            CHECK(p.x <= area.x1);
            CHECK(p.z >= area.z0);
            CHECK(p.z <= area.z1);
            CHECK(p.y == 2.0f);
        }
    }
    CHECK(makeRoute(area, 1, 5.0f, random).points.size() == 3); // at least a triangle
}

TEST_CASE("a position along the loop moves at the speed asked, repeats after a whole lap, and goes the way of the leg")
{
    std::mt19937 random(5);
    const Route route = makeRoute({-50.0f, -140.0f, 50.0f, -50.0f, 0.0f}, 5, 20.0f, random);
    const OnRoute start = alongRoute(route, 0.0f);
    CHECK(distanceBetween(start.position, route.points[0]) < 1e-4f);
    const OnRoute lap = alongRoute(route, route.length);
    CHECK(distanceBetween(lap.position, start.position) < 1e-2f);
    CHECK(distanceBetween(alongRoute(route, -route.length).position, start.position) < 1e-2f);
    for (float d = 0.0f; d < route.length; d += 0.5f) {
        const OnRoute a = alongRoute(route, d);
        const OnRoute b = alongRoute(route, d + 0.1f);
        CHECK(distanceBetween(a.position, b.position) <= 0.1f + 1e-3f); // never faster than the distance
        CHECK(distanceBetween(a.direction, {0.0f, 0.0f, 0.0f}) == doctest::Approx(1.0f).epsilon(1e-3));
    }
}

TEST_CASE("a route with no points stands still, and drones are a share of the guards")
{
    const Route none;
    CHECK(alongRoute(none, 5.0f).position == Lens::Vec3{});
    CHECK(guardCount(Preset::Ultra) > guardCount(Preset::High));
    CHECK(guardCount(Preset::High) > guardCount(Preset::Medium));
    CHECK(guardCount(Preset::Medium) > guardCount(Preset::Low));
    CHECK(droneCount(Preset::Ultra) == guardCount(Preset::Ultra) / 4);
}
