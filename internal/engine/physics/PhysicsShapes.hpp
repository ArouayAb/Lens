#pragma once

#include <lens/scene/Components.hpp>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // A collider placed in the world: plain geometry, with no scene and no entities, so every function here is a function of numbers and can be tested with
    // numbers. Three kinds of shape (see Collider). A sphere is a capsule whose two ends are the same point, and both are a line segment `a` to `b` with a radius.
    //
    // Everything works with the signed distance of a shape: how far a point is from it, negative inside. The distance to a convex shape is a convex function of the
    // point (along any line it only goes down and then up), which is what makes the tests below simple and exact: the closest a segment comes to a shape is the minimum
    // of the distance along it, found by narrowing in on it, and a sphere can be moved along a ray safely by the distance it still has to go.
    struct Shape {
        ColliderShape kind{ColliderShape::Box};
        Vec3 center;                                                 // the middle of any of them
        Vec3 axis[3]{Vec3::unitX(), Vec3::unitY(), Vec3::unitZ()};   // a box's directions, unit length (axis[1] is also the way a capsule stands)
        Vec3 half;                                                   // a box's half sizes along its axes
        float radius{0.0f};                                          // a sphere's or a capsule's
        Vec3 a;                                                      // the ends of the line of a sphere (both the centre) or a capsule
        Vec3 b;
    };

    struct Aabb {
        Vec3 min;
        Vec3 max;
    };

    // The shape of a collider on an entity that is placed in the world by `world` (see Collider for what takes the scale). Negative sizes count as positive.
    [[nodiscard]] Shape makeShape(const Collider& collider, const Mat4& world);
    [[nodiscard]] Shape makeSphere(const Vec3& center, float radius);
    [[nodiscard]] Shape makeCapsule(const Vec3& from, const Vec3& to, float radius);
    [[nodiscard]] Shape makeBox(const Vec3& center, const Quat& rotation, const Vec3& half);

    // The box around a shape that is lined up with the world's axes.
    [[nodiscard]] Aabb boundsOf(const Shape& shape);
    [[nodiscard]] bool boundsOverlap(const Aabb& a, const Aabb& b);

    // How far a point is from a shape (negative inside: how far in from the nearest face), and the way the shape faces at the nearest place (length 1; for a point
    // inside, the way out through the nearest face). `normal` may be null.
    [[nodiscard]] float signedDistance(const Shape& shape, const Vec3& point, Vec3* normal = nullptr);

    // How close a line segment comes to a shape: the smallest signed distance of any point of the segment (a segment of no length is a point), where that is, and
    // the way the shape faces there.
    struct SegmentContact {
        float distance{0.0f};
        float t{0.0f};     // 0 at `from`, 1 at `to`
        Vec3 point;        // the point of the segment that is closest
        Vec3 normal;
    };
    [[nodiscard]] SegmentContact segmentVsShape(const Shape& shape, const Vec3& from, const Vec3& to);

    // Whether two shapes touch (touching counts).
    [[nodiscard]] bool shapesOverlap(const Shape& first, const Shape& second);

    // Where a ray (a direction of length 1) first enters a shape within `maxDistance`: its distance and the way the shape faces there. A ray that starts inside
    // enters at 0, and the normal is the opposite of the ray's direction.
    [[nodiscard]] bool rayVsShape(const Shape& shape, const Vec3& origin, const Vec3& direction, float maxDistance, float* distance, Vec3* normal);

    // How far a sphere, or a capsule given by its line segment and radius, can be moved along a direction (of length 1) before it touches the shape, and the way
    // the shape faces there. Touching from the start is distance 0. A move that never touches within `maxDistance` is false.
    [[nodiscard]] bool sweepVsShape(const Shape& shape, const Vec3& from, const Vec3& to, float radius, const Vec3& direction, float maxDistance, float* distance,
                                    Vec3* normal);

} // Lens::Internal
