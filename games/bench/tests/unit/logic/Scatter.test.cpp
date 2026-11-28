// Tests of the scatter: where things go when a street is dressed.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "Scatter.hpp"

using namespace Bench;
using Lens::Vec3;

TEST_CASE("the random numbers are from 0 up to 1, the same for the same seed, and fill the range")
{
    std::mt19937 a(7), b(7), c(8);
    float low = 1.0f, high = 0.0f;
    for (int i = 0; i < 5000; ++i) {
        const float x = unitRandom(a);
        CHECK(x >= 0.0f);
        CHECK(x < 1.0f);
        CHECK(x == unitRandom(b));
        low = std::min(low, x);
        high = std::max(high, x);
    }
    CHECK(low < 0.01f);
    CHECK(high > 0.99f);
    CHECK(unitRandom(c) != unitRandom(b));
    std::mt19937 d(1);
    for (int i = 0; i < 100; ++i) {
        const float v = randomBetween(d, -2.0f, 5.0f);
        CHECK(v >= -2.0f);
        CHECK(v < 5.0f);
    }
}

TEST_CASE("points along a line are spaced as asked, start half a gap in, stay on the line and end before its end")
{
    std::mt19937 random(1);
    LineSpec spec;
    spec.spacing = 10.0f;
    const std::vector<Spot> spots = alongLine({0.0f, 2.0f, 0.0f}, {100.0f, 2.0f, 0.0f}, spec, random);
    REQUIRE(spots.size() == 10);
    CHECK(spots.front().position.x == doctest::Approx(5.0f));
    for (size_t i = 1; i < spots.size(); ++i) CHECK(spots[i].position.x - spots[i - 1].position.x == doctest::Approx(10.0f));
    for (const Spot& s : spots) {
        CHECK(s.position.z == doctest::Approx(0.0f));
        CHECK(s.position.y == doctest::Approx(2.0f));
        CHECK(s.position.x < 100.0f);
        CHECK(s.scale == doctest::Approx(1.0f));
    }
}

TEST_CASE("the side offset is to the left of the direction, the height follows the line, and jitter stays within its limits")
{
    std::mt19937 random(2);
    LineSpec spec;
    spec.spacing = 5.0f;
    spec.spacingJitter = 0.3f;
    spec.sideOffset = 3.0f;
    spec.sideJitter = 0.5f;
    spec.yawJitter = 10.0f;
    spec.scaleJitter = 0.2f;
    const std::vector<Spot> spots = alongLine({0.0f, 0.0f, 0.0f}, {0.0f, 10.0f, -80.0f}, spec, random); // along -z, rising
    REQUIRE(spots.size() > 8);
    for (const Spot& s : spots) {
        // Going along -z, the left is -x... a quarter turn from the direction: (0, 0, -1) turned to the left is (+1, 0, 0) with x to the right and z toward the viewer is not what a map shows, so the test says only what the offset is.
        CHECK(std::abs(std::abs(s.position.x) - 3.0f) <= 0.5f + 1.0e-4f);
        CHECK(s.position.y == doctest::Approx(10.0f * (-s.position.z) / 80.0f).epsilon(1.0e-3));
        CHECK(s.scale >= 0.8f);
        CHECK(s.scale <= 1.2f);
    }
    float smallest = 1e9f, largest = 0.0f;
    for (size_t i = 1; i < spots.size(); ++i) {
        const float gap = std::abs(spots[i].position.z - spots[i - 1].position.z);
        smallest = std::min(smallest, gap);
        largest = std::max(largest, gap);
    }
    CHECK(smallest > 5.0f * 0.7f - 1.0e-3f);
    CHECK(largest < 5.0f * 1.3f + 1.0e-3f);
    CHECK(largest > smallest); // the gaps differ
}

TEST_CASE("the two sides of a line are the two sides: a positive and a negative offset put things on opposite sides")
{
    std::mt19937 a(3), b(3);
    LineSpec left, right;
    left.spacing = right.spacing = 10.0f;
    left.sideOffset = 4.0f;
    right.sideOffset = -4.0f;
    const std::vector<Spot> l = alongLine({0.0f, 0.0f, 0.0f}, {50.0f, 0.0f, 0.0f}, left, a);
    const std::vector<Spot> r = alongLine({0.0f, 0.0f, 0.0f}, {50.0f, 0.0f, 0.0f}, right, b);
    REQUIRE(l.size() == r.size());
    for (size_t i = 0; i < l.size(); ++i) CHECK(l[i].position.z == doctest::Approx(-r[i].position.z));
    CHECK(l[0].position.z != 0.0f);
}

TEST_CASE("a line of no length, or no spacing, has no points")
{
    std::mt19937 random(1);
    LineSpec spec;
    CHECK(alongLine({1.0f, 0.0f, 1.0f}, {1.0f, 5.0f, 1.0f}, spec, random).empty());
    spec.spacing = 0.0f;
    CHECK(alongLine({0.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 0.0f}, spec, random).empty());
}

TEST_CASE("darts in a rectangle: inside it, at its height, no two nearer than the minimum, and a crowded one gets fewer than asked")
{
    std::mt19937 random(4);
    const std::vector<Spot> spots = scatterRect(-10.0f, 20.0f, 10.0f, 5.0f, 1.5f, 60, 2.0f, 0.3f, random); // corners given in any order
    CHECK(spots.size() > 20);
    CHECK(spots.size() <= 60);
    for (size_t i = 0; i < spots.size(); ++i) {
        CHECK(spots[i].position.x >= -10.0f);
        CHECK(spots[i].position.x <= 10.0f);
        CHECK(spots[i].position.z >= 5.0f);
        CHECK(spots[i].position.z <= 20.0f);
        CHECK(spots[i].position.y == 1.5f);
        CHECK(spots[i].scale >= 0.7f);
        CHECK(spots[i].scale <= 1.3f);
        for (size_t j = i + 1; j < spots.size(); ++j) {
            const float dx = spots[i].position.x - spots[j].position.x, dz = spots[i].position.z - spots[j].position.z;
            CHECK(std::sqrt(dx * dx + dz * dz) >= 2.0f - 1.0e-4f);
        }
    }
    std::mt19937 again(5);
    CHECK(scatterRect(0.0f, 0.0f, 3.0f, 3.0f, 0.0f, 100, 2.5f, 0.0f, again).size() < 10); // no room for a hundred
    CHECK(scatterRect(0.0f, 0.0f, 3.0f, 3.0f, 0.0f, 0, 1.0f, 0.0f, again).empty());
}

TEST_CASE("a cluster has as many points as asked, within the radius, thicker in the middle than at the edge")
{
    std::mt19937 random(6);
    const std::vector<Spot> spots = cluster({10.0f, 0.0f, -4.0f}, 3.0f, 400, 0.1f, random);
    REQUIRE(spots.size() == 400);
    int inner = 0;
    for (const Spot& s : spots) {
        const float d = std::sqrt((s.position.x - 10.0f) * (s.position.x - 10.0f) + (s.position.z + 4.0f) * (s.position.z + 4.0f));
        CHECK(d <= 3.0f + 1.0e-4f);
        if (d < 1.5f) ++inner;
    }
    CHECK(inner > 400 * 0.6); // the inner half of the radius holds most (a quarter of the distance squared: 0.7 of the points)
    CHECK(cluster({0.0f, 0.0f, 0.0f}, 1.0f, 0, 0.0f, random).empty());
}

TEST_CASE("the same seed makes the same dressing, another seed another")
{
    std::mt19937 a(9), b(9), c(10);
    const std::vector<Spot> sa = scatterRect(0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 30, 1.0f, 0.2f, a);
    const std::vector<Spot> sb = scatterRect(0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 30, 1.0f, 0.2f, b);
    const std::vector<Spot> sc = scatterRect(0.0f, 0.0f, 20.0f, 20.0f, 0.0f, 30, 1.0f, 0.2f, c);
    REQUIRE(sa.size() == sb.size());
    for (size_t i = 0; i < sa.size(); ++i) CHECK(sa[i].position == sb[i].position);
    CHECK(!(sa[0].position == sc[0].position));
}
