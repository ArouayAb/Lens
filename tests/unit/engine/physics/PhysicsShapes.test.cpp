// Tests of PhysicsShapes: the geometry of colliders, with plain numbers: placing shapes, distances, overlaps, rays and sweeps.
#include <doctest/doctest.h>

#include <cmath>
#include "engine/physics/PhysicsShapes.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    const Angle quarter = Angle::degrees(90.0f);

    Shape unitBox() { return makeBox({0, 0, 0}, Quat{}, {1, 1, 1}); }
    Shape unitSphere() { return makeSphere({0, 0, 0}, 1.0f); }
    Shape tallCapsule() { return makeCapsule({0, -1, 0}, {0, 1, 0}, 0.5f); }

    void checkVec(const Vec3& actual, const Vec3& expected, float tolerance = 1e-4f)
    {
        CHECK(actual.x == doctest::Approx(expected.x).epsilon(tolerance).scale(1.0));
        CHECK(actual.y == doctest::Approx(expected.y).epsilon(tolerance).scale(1.0));
        CHECK(actual.z == doctest::Approx(expected.z).epsilon(tolerance).scale(1.0));
    }

} // namespace

// --- Placing --------------------------------------------------------------------------------------------------------

TEST_CASE("a box takes all of the entity's placement: where, how it is turned and the scale on each axis")
{
    Transform place;
    place.position = {10.0f, 0.0f, 0.0f};
    place.rotation = Quat::angleAxis(quarter, Vec3::unitY());
    place.scale = {2.0f, 1.0f, 3.0f};
    Collider collider;
    collider.shape = ColliderShape::Box;
    collider.size = {1.0f, 1.0f, 1.0f};
    collider.offset = {1.0f, 0.0f, 0.0f};

    const Shape shape = makeShape(collider, place.matrix());
    CHECK(shape.kind == ColliderShape::Box);
    checkVec(shape.half, {2.0f, 1.0f, 3.0f});
    checkVec(shape.axis[0], {0.0f, 0.0f, -1.0f}); // a quarter turn about y takes +x to -z
    checkVec(shape.center, {10.0f, 0.0f, -2.0f}); // the offset of 1 along x is 2 after the scale, and then turned
}

TEST_CASE("a sphere takes the largest scale and a capsule the largest across and the scale along, so they stay round")
{
    Transform place;
    place.scale = {1.0f, 3.0f, 2.0f};
    Collider sphere;
    sphere.shape = ColliderShape::Sphere;
    sphere.size = {0.5f, 0.0f, 0.0f};
    CHECK(makeShape(sphere, place.matrix()).radius == doctest::Approx(1.5f));

    Collider capsule;
    capsule.shape = ColliderShape::Capsule;
    capsule.size = {0.5f, 1.0f, 0.0f};
    const Shape shape = makeShape(capsule, place.matrix());
    CHECK(shape.radius == doctest::Approx(1.0f)); // 0.5 times the larger of the scales across (x and z)
    checkVec(shape.a, {0.0f, -3.0f, 0.0f});       // half the straight part is 1, scaled by 3 along y
    checkVec(shape.b, {0.0f, 3.0f, 0.0f});
}

TEST_CASE("sizes below zero count as above, and a collider on something with no size does not break")
{
    Collider collider;
    collider.size = {-1.0f, -2.0f, -3.0f};
    checkVec(makeShape(collider, Mat4::identity()).half, {1.0f, 2.0f, 3.0f});

    Transform flat;
    flat.scale = {0.0f, 0.0f, 0.0f};
    const Shape shape = makeShape(Collider{}, flat.matrix());
    CHECK(std::isfinite(shape.axis[0].x));
    CHECK(shape.half.x == 0.0f);
}

TEST_CASE("the box around a shape holds it, also when it is turned")
{
    const Aabb sphere = boundsOf(makeSphere({1, 2, 3}, 0.5f));
    checkVec(sphere.min, {0.5f, 1.5f, 2.5f});
    checkVec(sphere.max, {1.5f, 2.5f, 3.5f});

    const Aabb capsule = boundsOf(tallCapsule());
    checkVec(capsule.min, {-0.5f, -1.5f, -0.5f});
    checkVec(capsule.max, {0.5f, 1.5f, 0.5f});

    const Aabb turned = boundsOf(makeBox({0, 0, 0}, Quat::angleAxis(Angle::degrees(45.0f), Vec3::unitY()), {1, 1, 1}));
    CHECK(turned.max.x == doctest::Approx(std::sqrt(2.0f)).epsilon(1e-4));
    CHECK(turned.max.y == doctest::Approx(1.0f));
    CHECK(turned.max.z == doctest::Approx(std::sqrt(2.0f)).epsilon(1e-4));

    CHECK(boundsOverlap(sphere, boundsOf(makeSphere({1.9f, 2, 3}, 0.5f))));
    CHECK_FALSE(boundsOverlap(sphere, boundsOf(makeSphere({3, 2, 3}, 0.5f))));
    CHECK(boundsOverlap(sphere, boundsOf(makeSphere({2.0f, 2, 3}, 0.5f)))); // touching counts
}

// --- Distance -------------------------------------------------------------------------------------------------------

TEST_CASE("the distance to a sphere is the distance to its middle less its radius, negative inside, with the way it faces")
{
    Vec3 normal;
    CHECK(signedDistance(unitSphere(), {3, 0, 0}, &normal) == doctest::Approx(2.0f));
    checkVec(normal, {1, 0, 0});
    CHECK(signedDistance(unitSphere(), {0.5f, 0, 0}, &normal) == doctest::Approx(-0.5f));
    checkVec(normal, {1, 0, 0});
    CHECK(signedDistance(unitSphere(), {0, 0, 0}, &normal) == doctest::Approx(-1.0f));
    CHECK(length(normal) == doctest::Approx(1.0f)); // at the very middle there is no way: one is chosen
}

TEST_CASE("the distance to a box is straight to a face, to an edge or to a corner, and negative inside")
{
    Vec3 normal;
    CHECK(signedDistance(unitBox(), {3, 0, 0}, &normal) == doctest::Approx(2.0f));
    checkVec(normal, {1, 0, 0});
    CHECK(signedDistance(unitBox(), {2, 2, 0}, &normal) == doctest::Approx(std::sqrt(2.0f)).epsilon(1e-4));
    checkVec(normal, {0.7071f, 0.7071f, 0.0f}, 1e-3f);
    CHECK(signedDistance(unitBox(), {2, 2, 2}, &normal) == doctest::Approx(std::sqrt(3.0f)).epsilon(1e-4));
    CHECK(signedDistance(unitBox(), {0.2f, 0.9f, 0.0f}, &normal) == doctest::Approx(-0.1f));
    checkVec(normal, {0, 1, 0}); // the nearest face is the top
    CHECK(signedDistance(unitBox(), {-0.2f, 0.0f, -0.95f}, &normal) == doctest::Approx(-0.05f));
    checkVec(normal, {0, 0, -1});
    CHECK(signedDistance(unitBox(), {1, 0, 0}) == doctest::Approx(0.0f).scale(1.0)); // on the face
}

TEST_CASE("the distance to a turned box is measured in its own directions")
{
    const Shape turned = makeBox({0, 0, 0}, Quat::angleAxis(Angle::degrees(45.0f), Vec3::unitZ()), {1, 1, 1});
    CHECK(signedDistance(turned, {1.2f, 0.0f, 0.0f}) < 0.0f); // the corner reaches 1.414 along x
    CHECK(signedDistance(turned, {1.6f, 0.0f, 0.0f}) > 0.0f);
    Vec3 normal;
    static_cast<void>(signedDistance(turned, {3.0f, 0.0f, 0.0f}, &normal));
    checkVec(normal, {1.0f, 0.0f, 0.0f}, 1e-3f); // straight out from a corner that points along x
}

TEST_CASE("the distance to a capsule is to its middle line less its radius")
{
    Vec3 normal;
    CHECK(signedDistance(tallCapsule(), {2, 0, 0}, &normal) == doctest::Approx(1.5f));
    checkVec(normal, {1, 0, 0});
    CHECK(signedDistance(tallCapsule(), {0, 3, 0}, &normal) == doctest::Approx(1.5f)); // above the round end
    checkVec(normal, {0, 1, 0});
    CHECK(signedDistance(tallCapsule(), {0.25f, 0, 0}) == doctest::Approx(-0.25f));
}

TEST_CASE("how close a segment comes to a shape: the smallest distance along it, where, and the way the shape faces")
{
    const SegmentContact past = segmentVsShape(unitSphere(), {-5, 2, 0}, {5, 2, 0});
    CHECK(past.distance == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(past.t == doctest::Approx(0.5f).epsilon(1e-3));
    checkVec(past.normal, {0, 1, 0}, 1e-2f); // the closest point is found to a thousandth or so of the length: the normal there is as well

    const SegmentContact through = segmentVsShape(unitBox(), {-5, 0, 0}, {5, 0, 0});
    CHECK(through.distance == doctest::Approx(-1.0f).epsilon(1e-3)); // goes through the middle: the deepest it gets is 1 in from a face

    const SegmentContact end = segmentVsShape(unitSphere(), {3, 0, 0}, {10, 0, 0});
    CHECK(end.distance == doctest::Approx(2.0f).epsilon(1e-4)); // it only gets further: the closest is its start
    CHECK(end.t == doctest::Approx(0.0f).scale(1.0).epsilon(1e-3));
    checkVec(end.point, {3, 0, 0});

    const SegmentContact point = segmentVsShape(unitSphere(), {3, 0, 0}, {3, 0, 0}); // a segment of no length is a point
    CHECK(point.distance == doctest::Approx(2.0f));
}

// --- Overlap --------------------------------------------------------------------------------------------------------

TEST_CASE("spheres overlap when their middles are nearer than their radii together, touching counts")
{
    CHECK(shapesOverlap(unitSphere(), makeSphere({1.5f, 0, 0}, 1.0f)));
    CHECK(shapesOverlap(unitSphere(), makeSphere({1.99f, 0, 0}, 1.0f)));
    CHECK_FALSE(shapesOverlap(unitSphere(), makeSphere({2.01f, 0, 0}, 1.0f)));
}

TEST_CASE("a sphere and a box overlap at a face, an edge and a corner, and not near them")
{
    CHECK(shapesOverlap(unitBox(), makeSphere({1.4f, 0, 0}, 0.5f)));            // a face
    CHECK_FALSE(shapesOverlap(unitBox(), makeSphere({1.6f, 0, 0}, 0.5f)));
    CHECK(shapesOverlap(unitBox(), makeSphere({1.3f, 1.3f, 0}, 0.5f)));         // an edge: 0.42 from it
    CHECK_FALSE(shapesOverlap(unitBox(), makeSphere({1.5f, 1.5f, 0}, 0.5f)));   // 0.71 from it
    CHECK(shapesOverlap(unitBox(), makeSphere({1.2f, 1.2f, 1.2f}, 0.5f)));      // a corner
    CHECK_FALSE(shapesOverlap(unitBox(), makeSphere({1.5f, 1.5f, 1.5f}, 0.5f)));
    CHECK(shapesOverlap(unitBox(), makeSphere({0.0f, 0.0f, 0.0f}, 0.1f)));      // inside
    CHECK(shapesOverlap(makeSphere({1.4f, 0, 0}, 0.5f), unitBox()));            // the order does not matter
}

TEST_CASE("capsules overlap spheres, boxes and each other along their whole length")
{
    CHECK(shapesOverlap(tallCapsule(), makeSphere({0.9f, 0.5f, 0}, 0.5f)));           // beside the straight part
    CHECK(shapesOverlap(tallCapsule(), makeSphere({0.0f, 1.9f, 0}, 0.5f)));           // over a round end
    CHECK_FALSE(shapesOverlap(tallCapsule(), makeSphere({0.0f, 2.1f, 0}, 0.5f)));
    CHECK(shapesOverlap(tallCapsule(), makeBox({0.9f, 0, 0}, Quat{}, {0.5f, 0.5f, 0.5f})));  // the box's near face is at 0.4, inside the radius of 0.5
    CHECK_FALSE(shapesOverlap(tallCapsule(), makeBox({2.0f, 0, 0}, Quat{}, {0.5f, 0.5f, 0.5f})));
    const Shape crossing = makeCapsule({-1, 0, 0}, {1, 0, 0}, 0.2f); // lying across the standing one, through its middle
    CHECK(shapesOverlap(tallCapsule(), crossing));
    CHECK_FALSE(shapesOverlap(tallCapsule(), makeCapsule({-1, 0, 3}, {1, 0, 3}, 0.2f)));
    CHECK(shapesOverlap(tallCapsule(), makeCapsule({0.99f, -1, 0}, {0.99f, 1, 0}, 0.5f))); // side by side, just touching
}

TEST_CASE("boxes overlap when no direction keeps them apart, turned ones too")
{
    const Quat none;
    CHECK(shapesOverlap(unitBox(), makeBox({1.9f, 0, 0}, none, {1, 1, 1})));
    CHECK_FALSE(shapesOverlap(unitBox(), makeBox({2.1f, 0, 0}, none, {1, 1, 1})));

    // A box turned an eighth reaches 1.414 at its corner: at 2.3 it touches, and the plain one does not.
    const Quat eighth = Quat::angleAxis(Angle::degrees(45.0f), Vec3::unitZ());
    CHECK_FALSE(shapesOverlap(unitBox(), makeBox({2.3f, 0, 0}, none, {1, 1, 1})));
    CHECK(shapesOverlap(unitBox(), makeBox({2.3f, 0, 0}, eighth, {1, 1, 1})));
    CHECK_FALSE(shapesOverlap(unitBox(), makeBox({2.5f, 0, 0}, eighth, {1, 1, 1})));

    // One box inside another, and two that cross like a plus.
    CHECK(shapesOverlap(unitBox(), makeBox({0, 0, 0}, none, {0.1f, 0.1f, 0.1f})));
    CHECK(shapesOverlap(makeBox({0, 0, 0}, none, {3, 0.1f, 0.1f}), makeBox({0, 0, 0}, none, {0.1f, 3, 0.1f})));
    CHECK_FALSE(shapesOverlap(makeBox({0, 0, 0}, none, {3, 0.1f, 0.1f}), makeBox({0, 0, 1}, none, {0.1f, 3, 0.1f})));
}

// --- Rays -----------------------------------------------------------------------------------------------------------

TEST_CASE("a ray hits a sphere where it enters, with the way the sphere faces there")
{
    float distance = 0.0f;
    Vec3 normal;
    REQUIRE(rayVsShape(unitSphere(), {0, 0, -5}, {0, 0, 1}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(4.0f));
    checkVec(normal, {0, 0, -1});
    CHECK_FALSE(rayVsShape(unitSphere(), {0, 2, -5}, {0, 0, 1}, 100.0f, &distance, &normal));   // passes by
    CHECK_FALSE(rayVsShape(unitSphere(), {0, 0, -5}, {0, 0, -1}, 100.0f, &distance, &normal));  // points away
    CHECK_FALSE(rayVsShape(unitSphere(), {0, 0, -5}, {0, 0, 1}, 3.0f, &distance, &normal));     // too short
    CHECK(rayVsShape(unitSphere(), {0, 0, -5}, {0, 0, 1}, 4.01f, &distance, &normal));          // just long enough
}

TEST_CASE("a ray that starts inside hits at 0, facing back against the ray")
{
    float distance = -1.0f;
    Vec3 normal;
    REQUIRE(rayVsShape(unitBox(), {0, 0, 0}, {0, 1, 0}, 10.0f, &distance, &normal));
    CHECK(distance == 0.0f);
    checkVec(normal, {0, -1, 0});
    REQUIRE(rayVsShape(unitSphere(), {0.5f, 0, 0}, {1, 0, 0}, 10.0f, &distance, &normal));
    CHECK(distance == 0.0f);
}

TEST_CASE("a ray hits the face of a box that it meets first, also when the box is turned, and misses it when parallel outside")
{
    float distance = 0.0f;
    Vec3 normal;
    REQUIRE(rayVsShape(unitBox(), {-5, 0.5f, 0.5f}, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(4.0f));
    checkVec(normal, {-1, 0, 0});
    REQUIRE(rayVsShape(unitBox(), {0.3f, 5, -0.2f}, {0, -1, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(4.0f));
    checkVec(normal, {0, 1, 0});

    const Shape turned = makeBox({0, 0, 0}, Quat::angleAxis(Angle::degrees(45.0f), Vec3::unitY()), {1, 1, 1});
    REQUIRE(rayVsShape(turned, {-5, 0, 0}, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(5.0f - std::sqrt(2.0f)).epsilon(1e-4)); // it meets the corner
    CHECK_FALSE(rayVsShape(unitBox(), {-5, 2, 0}, {1, 0, 0}, 100.0f, &distance, &normal));  // parallel to the faces, above the box
    CHECK_FALSE(rayVsShape(unitBox(), {-5, 0, 3}, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK_FALSE(rayVsShape(unitBox(), {5, 0, 0}, {1, 0, 0}, 100.0f, &distance, &normal));    // the box is behind it
}

TEST_CASE("a ray hits the side and the round ends of a capsule, and misses what passes outside it")
{
    float distance = 0.0f;
    Vec3 normal;
    REQUIRE(rayVsShape(tallCapsule(), {-5, 0, 0}, {1, 0, 0}, 100.0f, &distance, &normal)); // the side
    CHECK(distance == doctest::Approx(4.5f));
    checkVec(normal, {-1, 0, 0});
    REQUIRE(rayVsShape(tallCapsule(), {0, 5, 0}, {0, -1, 0}, 100.0f, &distance, &normal)); // down the axis, onto the end
    CHECK(distance == doctest::Approx(3.5f));
    checkVec(normal, {0, 1, 0});
    REQUIRE(rayVsShape(tallCapsule(), {-5, 1.4f, 0}, {1, 0, 0}, 100.0f, &distance, &normal)); // across the round end, a little off its middle
    CHECK(distance > 4.5f);
    CHECK_FALSE(rayVsShape(tallCapsule(), {-5, 0, 0.6f}, {1, 0, 0}, 100.0f, &distance, &normal)); // passes just outside
    CHECK_FALSE(rayVsShape(tallCapsule(), {-5, 1.6f, 0}, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK_FALSE(rayVsShape(tallCapsule(), {1.0f, 5, 0}, {0, -1, 0}, 100.0f, &distance, &normal)); // down the axis, beside the capsule
}

TEST_CASE("a capsule of no length is a sphere to a ray")
{
    float distance = 0.0f;
    Vec3 normal;
    const Shape point = makeCapsule({0, 0, 0}, {0, 0, 0}, 1.0f);
    REQUIRE(rayVsShape(point, {0, 0, -5}, {0, 0, 1}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(4.0f));
}

// --- Sweeps ---------------------------------------------------------------------------------------------------------

TEST_CASE("a sphere moved at a shape stops when it touches: the distance is what is left of the gap")
{
    float distance = 0.0f;
    Vec3 normal;
    REQUIRE(sweepVsShape(unitBox(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(3.5f).epsilon(1e-3));
    checkVec(normal, {-1, 0, 0}, 1e-3f);
    REQUIRE(sweepVsShape(unitSphere(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(3.5f).epsilon(1e-3));
    REQUIRE(sweepVsShape(tallCapsule(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(4.0f).epsilon(1e-3)); // 5 - the capsule's radius - the sphere's
}

TEST_CASE("a sphere that passes by, is stopped too soon, or goes the other way does not touch")
{
    float distance = 0.0f;
    Vec3 normal;
    CHECK_FALSE(sweepVsShape(unitBox(), {-5, 3, 0}, {-5, 3, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK_FALSE(sweepVsShape(unitBox(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {1, 0, 0}, 3.0f, &distance, &normal));
    CHECK_FALSE(sweepVsShape(unitBox(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {-1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(sweepVsShape(unitBox(), {-5, 0, 0}, {-5, 0, 0}, 0.5f, {1, 0, 0}, 3.6f, &distance, &normal));
}

TEST_CASE("a sphere that starts touching or inside is stopped at once")
{
    float distance = -1.0f;
    Vec3 normal;
    REQUIRE(sweepVsShape(unitBox(), {-1.5f, 0, 0}, {-1.5f, 0, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(0.0f).scale(1.0).epsilon(1e-3));
    REQUIRE(sweepVsShape(unitBox(), {0, 0, 0}, {0, 0, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == 0.0f);
}

TEST_CASE("a capsule moved at a wall stops with its side at the wall, and one moved down stops on its end")
{
    const Shape wall = makeBox({0, 0, 0}, Quat{}, {1, 5, 5});
    float distance = 0.0f;
    Vec3 normal;
    REQUIRE(sweepVsShape(wall, {-5, -1, 0}, {-5, 1, 0}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(3.5f).epsilon(1e-3));
    checkVec(normal, {-1, 0, 0}, 1e-3f);

    const Shape floor = makeBox({0, -1, 0}, Quat{}, {10, 1, 10}); // its top is at y = 0
    REQUIRE(sweepVsShape(floor, {0, 3, 0}, {0, 5, 0}, 0.5f, {0, -1, 0}, 100.0f, &distance, &normal)); // the capsule's lower end is 0.5 above it at y = 3
    CHECK(distance == doctest::Approx(2.5f).epsilon(1e-3));
    checkVec(normal, {0, 1, 0}, 1e-3f);
    CHECK_FALSE(sweepVsShape(wall, {-5, -1, 20}, {-5, 1, 20}, 0.5f, {1, 0, 0}, 100.0f, &distance, &normal)); // beside the wall, off its end
}

TEST_CASE("a sphere moved along a surface never touches it, however far, and one that goes down a hair touches far along")
{
    const Shape floor = makeBox({0, -1, 0}, Quat{}, {50, 1, 50}); // its top is at y = 0
    float distance = 0.0f;
    Vec3 normal;
    // Level, 0.01 above the floor: the gap stays what it is.
    CHECK_FALSE(sweepVsShape(floor, {-40, 0.51f, 0}, {-40, 0.51f, 0}, 0.5f, {1, 0, 0}, 80.0f, &distance, &normal));
    // Going up a little: it moves away.
    CHECK_FALSE(sweepVsShape(floor, {-40, 0.51f, 0}, {-40, 0.51f, 0}, 0.5f, normalize(Vec3{1.0f, 0.001f, 0.0f}), 80.0f, &distance, &normal));
    // Going down 0.0005 for each 1 along: the 0.01 gap is gone after 20.
    REQUIRE(sweepVsShape(floor, {-40, 0.51f, 0}, {-40, 0.51f, 0}, 0.5f, normalize(Vec3{1.0f, -0.0005f, 0.0f}), 80.0f, &distance, &normal));
    CHECK(distance == doctest::Approx(20.0f).epsilon(0.01));
    checkVec(normal, {0, 1, 0}, 1e-3f);
}
