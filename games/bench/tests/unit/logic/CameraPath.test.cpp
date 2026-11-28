// Tests of CameraPath: a smooth route that is the same in every run.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "CameraPath.hpp"

using namespace Bench;
using Lens::Vec3;

namespace {

    float distance(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

    CameraPath route()
    {
        return CameraPath({{0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -10.0f}, 50.0f},
                           {2.0f, {10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -10.0f}, 60.0f},
                           {5.0f, {10.0f, 10.0f, 0.0f}, {5.0f, 0.0f, -10.0f}, 40.0f},
                           {6.0f, {0.0f, 10.0f, 5.0f}, {5.0f, 0.0f, -10.0f}, 40.0f}});
    }

} // namespace

TEST_CASE("a path needs a key, and keys given out of order are put in order of time")
{
    CHECK_THROWS_AS(CameraPath({}), std::invalid_argument);
    const CameraPath path({{4.0f, {4.0f, 0.0f, 0.0f}, {}, 50.0f}, {0.0f, {0.0f, 0.0f, 0.0f}, {}, 50.0f}, {2.0f, {2.0f, 0.0f, 0.0f}, {}, 50.0f}});
    CHECK(path.duration() == doctest::Approx(4.0f));
    CHECK(path.keys().front().time == 0.0f);
    CHECK(path.at(2.0f).position.x == doctest::Approx(2.0f));
}

TEST_CASE("the camera passes through every key at its time")
{
    const CameraPath path = route();
    for (const CameraKey& key : path.keys()) {
        const CameraPose pose = path.at(key.time);
        CHECK(distance(pose.position, key.position) < 1.0e-4f);
        CHECK(distance(pose.target, key.target) < 1.0e-4f);
        CHECK(pose.fovDegrees == doctest::Approx(key.fovDegrees));
    }
}

TEST_CASE("before the first key and after the last the camera stays where the path starts and ends, and one key is a camera that stands still")
{
    const CameraPath path = route();
    CHECK(distance(path.at(-5.0f).position, path.keys().front().position) == 0.0f);
    CHECK(distance(path.at(100.0f).position, path.keys().back().position) == 0.0f);
    CHECK(path.duration() == doctest::Approx(6.0f));
    const CameraPath still({{3.0f, {1.0f, 2.0f, 3.0f}, {0.0f, 0.0f, 0.0f}, 45.0f}});
    CHECK(distance(still.at(0.0f).position, {1.0f, 2.0f, 3.0f}) == 0.0f);
    CHECK(distance(still.at(50.0f).position, {1.0f, 2.0f, 3.0f}) == 0.0f);
    CHECK(still.at(1.0f).fovDegrees == 45.0f);
}

TEST_CASE("the route is smooth: a small step in time is a small step in space, also through a key, and the same call gives the same answer")
{
    const CameraPath path = route();
    float biggest = 0.0f;
    for (float t = 0.0f; t < 6.0f; t += 0.01f) biggest = std::max(biggest, distance(path.at(t).position, path.at(t + 0.01f).position));
    CHECK(biggest < 0.3f); // the fastest part is 10 metres in 2 seconds, so about 0.05 in a hundredth of a second: nothing jumps
    for (float t = 0.0f; t < 6.0f; t += 0.37f) CHECK(distance(path.at(t).position, route().at(t).position) == 0.0f);
}

TEST_CASE("between two keys the camera is between them in the way the keys are")
{
    const CameraPath path({{0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, 40.0f}, {10.0f, {10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, 60.0f}});
    const CameraPose middle = path.at(5.0f);
    CHECK(middle.position.x == doctest::Approx(5.0f));
    CHECK(middle.fovDegrees == doctest::Approx(50.0f));
    CHECK(path.at(2.5f).position.x < path.at(7.5f).position.x); // it goes the right way
}
