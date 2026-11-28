// Tests of DebugDrawImpl: collects the lines a game asks for during a frame.
#include <doctest/doctest.h>

#include "engine/scene/DebugDrawImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("debug drawing does nothing while it is off")
{
    DebugDrawImpl debug;
    CHECK_FALSE(debug.enabled());
    debug.line({0, 0, 0}, {1, 1, 1});
    debug.sphere({0, 0, 0}, 1.0f);
    debug.axes(Transform{});
    CHECK(debug.vertices().empty());

    debug.setEnabled(true);
    debug.line({0, 0, 0}, {1, 1, 1});
    CHECK(debug.vertices().size() == 2);
    debug.setEnabled(false);
    debug.line({0, 0, 0}, {1, 1, 1});
    CHECK(debug.vertices().size() == 2); // unchanged
}

TEST_CASE("a line is two vertices with the colour of the line")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    debug.line({1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}, Color::fromBytes(10, 20, 30, 40));
    REQUIRE(debug.vertices().size() == 2);
    CHECK(debug.vertices()[0].x == 1.0f);
    CHECK(debug.vertices()[1].z == 6.0f);
    for (const DebugVertex& vertex : debug.vertices()) {
        CHECK(vertex.r == 10);
        CHECK(vertex.g == 20);
        CHECK(vertex.b == 30);
        CHECK(vertex.a == 40);
    }
    debug.clear();
    CHECK(debug.vertices().empty());
}

TEST_CASE("a box has 12 edges between its 8 corners")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    Transform at;
    at.position = {10.0f, 0.0f, 0.0f};
    debug.box(at, {1.0f, 2.0f, 3.0f});
    REQUIRE(debug.vertices().size() == 24);

    // Every corner is 1, 2 and 3 from the centre along the axes, and every edge is as long as one side (2, 4 or 6).
    int sides[3] = {0, 0, 0};
    for (size_t i = 0; i < 24; i += 2) {
        const DebugVertex& a = debug.vertices()[i];
        const DebugVertex& b = debug.vertices()[i + 1];
        CHECK(std::abs(a.x - 10.0f) == doctest::Approx(1.0f));
        CHECK(std::abs(a.y) == doctest::Approx(2.0f));
        CHECK(std::abs(a.z) == doctest::Approx(3.0f));
        const float length = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
        if (length == doctest::Approx(2.0f)) ++sides[0];
        else if (length == doctest::Approx(4.0f)) ++sides[1];
        else if (length == doctest::Approx(6.0f)) ++sides[2];
    }
    CHECK(sides[0] == 4); // four edges along each axis
    CHECK(sides[1] == 4);
    CHECK(sides[2] == 4);
}

TEST_CASE("a box can be turned and scaled with its transform, and boxBetween takes two corners")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    Transform turned;
    turned.rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY()); // a quarter turn about Y: x becomes -z
    turned.scale = {2.0f, 1.0f, 1.0f};
    debug.box(turned, {1.0f, 1.0f, 1.0f});
    // The box was 2 wide in x after scaling (half extent 2); turned, it is 2 along z (half extent 2).
    float largestZ = 0.0f;
    float largestX = 0.0f;
    for (const DebugVertex& vertex : debug.vertices()) {
        largestZ = std::max(largestZ, std::abs(vertex.z));
        largestX = std::max(largestX, std::abs(vertex.x));
    }
    CHECK(largestZ == doctest::Approx(2.0f));
    CHECK(largestX == doctest::Approx(1.0f));

    debug.clear();
    debug.boxBetween({0.0f, 0.0f, 0.0f}, {2.0f, 4.0f, 6.0f});
    REQUIRE(debug.vertices().size() == 24);
    float highest = 0.0f;
    for (const DebugVertex& vertex : debug.vertices()) highest = std::max(highest, vertex.z);
    CHECK(highest == doctest::Approx(6.0f));
}

TEST_CASE("a circle lies in the plane of its normal at the radius from its centre")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    const Vec3 centre{1.0f, 2.0f, 3.0f};
    const Vec3 normal = normalize(Vec3{1.0f, 1.0f, 0.0f});
    debug.circle(centre, 2.5f, normal, Color::white());
    REQUIRE(debug.vertices().size() == 2u * DebugDrawImpl::circleSegments);
    for (const DebugVertex& vertex : debug.vertices()) {
        const Vec3 offset = Vec3{vertex.x, vertex.y, vertex.z} - centre;
        CHECK(length(offset) == doctest::Approx(2.5f));        // on the circle
        CHECK(dot(offset, normal) == doctest::Approx(0.0f).epsilon(0.001)); // in the plane
    }
    // It closes: the last point is the first one.
    const auto& v = debug.vertices();
    CHECK(v.back().x == doctest::Approx(v.front().x).epsilon(0.001));
    CHECK(v.back().y == doctest::Approx(v.front().y).epsilon(0.001));

    // A normal pointing straight up (the case where the helper axis must change) and a zero normal.
    debug.clear();
    debug.circle(centre, 1.0f, {0.0f, 1.0f, 0.0f}, Color::white());
    CHECK(debug.vertices().size() == 2u * DebugDrawImpl::circleSegments);
    for (const DebugVertex& vertex : debug.vertices()) CHECK(vertex.y == doctest::Approx(2.0f));
    debug.clear();
    debug.circle(centre, 1.0f, {0.0f, 0.0f, 0.0f}, Color::white()); // no plane: nothing
    CHECK(debug.vertices().empty());
}

TEST_CASE("a sphere is three circles, axes are red green and blue, and a point is a cross")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    debug.sphere({0, 0, 0}, 1.0f);
    CHECK(debug.vertices().size() == 3u * 2u * DebugDrawImpl::circleSegments);

    debug.clear();
    debug.axes(Transform{}, 2.0f);
    REQUIRE(debug.vertices().size() == 6);
    CHECK(debug.vertices()[0].r == 255);  // x: red, towards +x
    CHECK(debug.vertices()[1].x == doctest::Approx(2.0f));
    CHECK(debug.vertices()[2].g == 255);  // y: green, up
    CHECK(debug.vertices()[3].y == doctest::Approx(2.0f));
    CHECK(debug.vertices()[4].b == 255);  // z: blue, towards +z
    CHECK(debug.vertices()[5].z == doctest::Approx(2.0f));

    debug.clear();
    debug.point({1, 1, 1}, 0.5f);
    CHECK(debug.vertices().size() == 6);
}

TEST_CASE("lines beyond the room in a frame are dropped and counted")
{
    DebugDrawImpl debug;
    debug.setEnabled(true);
    for (size_t i = 0; i < DebugDrawImpl::maxVertices / 2 + 10; ++i) debug.line({0, 0, 0}, {1, 0, 0});
    CHECK(debug.vertices().size() == DebugDrawImpl::maxVertices);
    CHECK(debug.droppedLines() == 10);
    debug.clear();
    CHECK(debug.droppedLines() == 0);
}
