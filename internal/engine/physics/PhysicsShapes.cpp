#include "engine/physics/PhysicsShapes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Lens::Internal {

    namespace {

        constexpr float tiny = 1e-9f;
        constexpr int narrowingSteps = 44;       // each one keeps two thirds: well below any size a game has
        constexpr int tracingSteps = 128;
        constexpr float touching = 1e-4f;        // closer than this to a shape, a swept sphere is touching it

        Vec3 absolute(const Vec3& v) { return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}; }
        float signOf(float value) { return value < 0.0f ? -1.0f : 1.0f; }

        Vec3 safeNormalize(const Vec3& v, const Vec3& fallback)
        {
            const float length2 = lengthSquared(v);
            return length2 > tiny ? v / std::sqrt(length2) : fallback;
        }

        // The point of the segment a-b that is nearest to p.
        Vec3 closestOnSegment(const Vec3& a, const Vec3& b, const Vec3& p)
        {
            const Vec3 ab = b - a;
            const float length2 = lengthSquared(ab);
            if (length2 <= tiny) return a;
            return a + ab * std::clamp(dot(p - a, ab) / length2, 0.0f, 1.0f);
        }

        // The first time a ray is inside a sphere, from the outside. Negative if it never is (a miss, or pointing away).
        float raySphere(const Vec3& origin, const Vec3& direction, const Vec3& center, float radius)
        {
            const Vec3 oc = origin - center;
            const float b = dot(oc, direction);
            const float c = dot(oc, oc) - radius * radius;
            const float disc = b * b - c;
            if (disc < 0.0f) return -1.0f;
            const float t = -b - std::sqrt(disc);
            return t;
        }

    } // namespace

    // --- Making shapes ----------------------------------------------------------------------------------------------

    Shape makeSphere(const Vec3& center, float radius)
    {
        Shape shape;
        shape.kind = ColliderShape::Sphere;
        shape.center = shape.a = shape.b = center;
        shape.radius = std::fabs(radius);
        return shape;
    }

    Shape makeCapsule(const Vec3& from, const Vec3& to, float radius)
    {
        Shape shape;
        shape.kind = ColliderShape::Capsule;
        shape.a = from;
        shape.b = to;
        shape.center = (from + to) * 0.5f;
        shape.axis[1] = safeNormalize(to - from, Vec3::unitY());
        shape.radius = std::fabs(radius);
        return shape;
    }

    Shape makeBox(const Vec3& center, const Quat& rotation, const Vec3& half)
    {
        Shape shape;
        shape.kind = ColliderShape::Box;
        shape.center = center;
        shape.axis[0] = rotation * Vec3::unitX();
        shape.axis[1] = rotation * Vec3::unitY();
        shape.axis[2] = rotation * Vec3::unitZ();
        shape.half = absolute(half);
        return shape;
    }

    Shape makeShape(const Collider& collider, const Mat4& world)
    {
        const Vec3 column0 = world[0].xyz();
        const Vec3 column1 = world[1].xyz();
        const Vec3 column2 = world[2].xyz();
        const float scaleX = length(column0);
        const float scaleY = length(column1);
        const float scaleZ = length(column2);
        const Vec3 axisX = safeNormalize(column0, Vec3::unitX());
        const Vec3 axisY = safeNormalize(column1, Vec3::unitY());
        const Vec3 axisZ = safeNormalize(column2, Vec3::unitZ());
        const Vec3 center = world.transformPoint(collider.offset);
        const Vec3 size = absolute(collider.size);

        Shape shape;
        shape.kind = collider.shape;
        shape.center = center;
        shape.axis[0] = axisX;
        shape.axis[1] = axisY;
        shape.axis[2] = axisZ;
        switch (collider.shape) {
            case ColliderShape::Box:
                shape.half = {size.x * scaleX, size.y * scaleY, size.z * scaleZ};
                break;
            case ColliderShape::Sphere:
                shape.radius = size.x * std::max({scaleX, scaleY, scaleZ});
                shape.a = shape.b = center;
                break;
            case ColliderShape::Capsule: {
                shape.radius = size.x * std::max(scaleX, scaleZ);
                const float halfLength = size.y * scaleY;
                shape.a = center - axisY * halfLength;
                shape.b = center + axisY * halfLength;
                break;
            }
        }
        return shape;
    }

    Aabb boundsOf(const Shape& shape)
    {
        if (shape.kind == ColliderShape::Box) {
            // The extent of a turned box along each world axis: the sum of its half sizes along its own axes, each by how much that axis points that way.
            Vec3 extent;
            for (int world = 0; world < 3; ++world) {
                extent[static_cast<size_t>(world)] = std::fabs(shape.axis[0][static_cast<size_t>(world)]) * shape.half.x +
                                                     std::fabs(shape.axis[1][static_cast<size_t>(world)]) * shape.half.y +
                                                     std::fabs(shape.axis[2][static_cast<size_t>(world)]) * shape.half.z;
            }
            return {shape.center - extent, shape.center + extent};
        }
        const Vec3 reach{shape.radius, shape.radius, shape.radius};
        return {min(shape.a, shape.b) - reach, max(shape.a, shape.b) + reach};
    }

    bool boundsOverlap(const Aabb& a, const Aabb& b)
    {
        return a.min.x <= b.max.x && b.min.x <= a.max.x && a.min.y <= b.max.y && b.min.y <= a.max.y && a.min.z <= b.max.z && b.min.z <= a.max.z;
    }

    // --- Distance ---------------------------------------------------------------------------------------------------

    float signedDistance(const Shape& shape, const Vec3& point, Vec3* normal)
    {
        switch (shape.kind) {
            case ColliderShape::Sphere:
            case ColliderShape::Capsule: {
                const Vec3 nearest = closestOnSegment(shape.a, shape.b, point);
                const Vec3 away = point - nearest;
                const float distance = length(away);
                if (normal != nullptr) *normal = safeNormalize(away, Vec3::unitY());
                return distance - shape.radius;
            }
            case ColliderShape::Box: {
                const Vec3 offset = point - shape.center;
                const float local[3] = {dot(offset, shape.axis[0]), dot(offset, shape.axis[1]), dot(offset, shape.axis[2])};
                const float half[3] = {shape.half.x, shape.half.y, shape.half.z};
                float past[3];       // how far beyond each face: positive outside, negative inside
                float outside[3];
                for (int i = 0; i < 3; ++i) {
                    past[i] = std::fabs(local[i]) - half[i];
                    outside[i] = std::max(past[i], 0.0f);
                }
                const float outsideLength = std::sqrt(outside[0] * outside[0] + outside[1] * outside[1] + outside[2] * outside[2]);
                if (outsideLength > 0.0f) {
                    if (normal != nullptr) {
                        Vec3 away;
                        for (int i = 0; i < 3; ++i) away += shape.axis[i] * (signOf(local[i]) * outside[i] / outsideLength);
                        *normal = away;
                    }
                    return outsideLength;
                }
                // Inside: the nearest face is the one the point is least far in from.
                int nearest = 0;
                for (int i = 1; i < 3; ++i) {
                    if (past[i] > past[nearest]) nearest = i;
                }
                if (normal != nullptr) *normal = shape.axis[nearest] * signOf(local[nearest]);
                return past[nearest];
            }
        }
        return 0.0f;
    }

    SegmentContact segmentVsShape(const Shape& shape, const Vec3& from, const Vec3& to)
    {
        SegmentContact contact;
        const Vec3 line = to - from;
        const auto at = [&](float t) { return from + line * t; };
        if (lengthSquared(line) <= tiny) {
            contact.distance = signedDistance(shape, from, &contact.normal);
            contact.point = from;
            return contact;
        }

        // The distance along the segment goes down and then up, so the smallest is where narrowing in on it ends (or at an end).
        float low = 0.0f;
        float high = 1.0f;
        for (int step = 0; step < narrowingSteps; ++step) {
            const float third = (high - low) / 3.0f;
            const float first = low + third;
            const float second = high - third;
            if (signedDistance(shape, at(first)) < signedDistance(shape, at(second))) high = second;
            else low = first;
        }
        float best = (low + high) * 0.5f;
        float bestDistance = signedDistance(shape, at(best));
        for (const float end : {0.0f, 1.0f}) {
            const float distance = signedDistance(shape, at(end));
            if (distance < bestDistance) {
                best = end;
                bestDistance = distance;
            }
        }
        contact.t = best;
        contact.point = at(best);
        contact.distance = signedDistance(shape, contact.point, &contact.normal);
        return contact;
    }

    // --- Overlap ----------------------------------------------------------------------------------------------------

    namespace {

        // Two boxes, by looking for a direction in which they are apart (the 15 that can be: the faces of each, and the edges of one against the edges of the other).
        bool boxesOverlap(const Shape& a, const Shape& b)
        {
            constexpr float epsilon = 1e-6f; // for edges that are nearly the same direction, whose cross product is nearly nothing
            const float ha[3] = {a.half.x, a.half.y, a.half.z};
            const float hb[3] = {b.half.x, b.half.y, b.half.z};
            float r[3][3];
            float absR[3][3];
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    r[i][j] = dot(a.axis[i], b.axis[j]);
                    absR[i][j] = std::fabs(r[i][j]) + epsilon;
                }
            }
            const Vec3 offset = b.center - a.center;
            const float t[3] = {dot(offset, a.axis[0]), dot(offset, a.axis[1]), dot(offset, a.axis[2])};

            for (int i = 0; i < 3; ++i) { // the faces of a
                const float reachB = hb[0] * absR[i][0] + hb[1] * absR[i][1] + hb[2] * absR[i][2];
                if (std::fabs(t[i]) > ha[i] + reachB) return false;
            }
            for (int j = 0; j < 3; ++j) { // the faces of b
                const float reachA = ha[0] * absR[0][j] + ha[1] * absR[1][j] + ha[2] * absR[2][j];
                if (std::fabs(t[0] * r[0][j] + t[1] * r[1][j] + t[2] * r[2][j]) > reachA + hb[j]) return false;
            }
            for (int i = 0; i < 3; ++i) { // an edge of a against an edge of b
                const int i1 = (i + 1) % 3;
                const int i2 = (i + 2) % 3;
                for (int j = 0; j < 3; ++j) {
                    const int j1 = (j + 1) % 3;
                    const int j2 = (j + 2) % 3;
                    const float reachA = ha[i1] * absR[i2][j] + ha[i2] * absR[i1][j];
                    const float reachB = hb[j1] * absR[i][j2] + hb[j2] * absR[i][j1];
                    if (std::fabs(t[i2] * r[i1][j] - t[i1] * r[i2][j]) > reachA + reachB) return false;
                }
            }
            return true;
        }

    } // namespace

    bool shapesOverlap(const Shape& first, const Shape& second)
    {
        if (first.kind == ColliderShape::Box && second.kind == ColliderShape::Box) return boxesOverlap(first, second);
        // At least one is a sphere or a capsule: it is a segment with a radius, and it touches the other when the segment comes within that radius of it.
        const bool firstRound = first.kind != ColliderShape::Box;
        const Shape& round = firstRound ? first : second;
        const Shape& other = firstRound ? second : first;
        return segmentVsShape(other, round.a, round.b).distance <= round.radius;
    }

    // --- Rays and sweeps --------------------------------------------------------------------------------------------

    bool rayVsShape(const Shape& shape, const Vec3& origin, const Vec3& direction, float maxDistance, float* distance, Vec3* normal)
    {
        if (signedDistance(shape, origin) <= 0.0f) {
            if (distance != nullptr) *distance = 0.0f;
            if (normal != nullptr) *normal = direction * -1.0f;
            return true;
        }

        float hit = -1.0f;
        Vec3 faces;
        switch (shape.kind) {
            case ColliderShape::Box: {
                const Vec3 offset = origin - shape.center;
                float nearest = -std::numeric_limits<float>::max();
                float farthest = std::numeric_limits<float>::max();
                int enteredBy = 0;
                const float half[3] = {shape.half.x, shape.half.y, shape.half.z};
                for (int i = 0; i < 3; ++i) {
                    const float o = dot(offset, shape.axis[i]);
                    const float d = dot(direction, shape.axis[i]);
                    if (std::fabs(d) < tiny) {
                        if (std::fabs(o) > half[i]) return false; // parallel to this pair of faces and outside them
                        continue;
                    }
                    float t1 = (-half[i] - o) / d;
                    float t2 = (half[i] - o) / d;
                    if (t1 > t2) std::swap(t1, t2);
                    if (t1 > nearest) {
                        nearest = t1;
                        enteredBy = i;
                    }
                    farthest = std::min(farthest, t2);
                    if (nearest > farthest) return false;
                }
                if (farthest < 0.0f) return false;
                hit = nearest;
                faces = shape.axis[enteredBy] * -signOf(dot(direction, shape.axis[enteredBy]));
                break;
            }
            case ColliderShape::Sphere:
                hit = raySphere(origin, direction, shape.center, shape.radius);
                break;
            case ColliderShape::Capsule: {
                // The body is a cylinder along the segment, with a sphere at each end; the ray enters the capsule where it first enters any of them.
                const Vec3 axis = shape.b - shape.a;
                const float axisLength2 = dot(axis, axis);
                float best = std::numeric_limits<float>::max();
                if (axisLength2 > tiny) {
                    const Vec3 fromA = origin - shape.a;
                    const float alongRay = dot(axis, direction);
                    const float alongStart = dot(axis, fromA);
                    const float a = axisLength2 - alongRay * alongRay;
                    const float b = axisLength2 * dot(direction, fromA) - alongStart * alongRay;
                    const float c = axisLength2 * dot(fromA, fromA) - alongStart * alongStart - shape.radius * shape.radius * axisLength2;
                    if (a > 1e-9f * axisLength2) { // not parallel to the axis
                        const float disc = b * b - a * c;
                        if (disc >= 0.0f) {
                            const float t = (-b - std::sqrt(disc)) / a;
                            const float along = alongStart + t * alongRay;
                            if (t >= 0.0f && along > 0.0f && along < axisLength2) best = t;
                        }
                    }
                }
                for (const Vec3& end : {shape.a, shape.b}) {
                    const float t = raySphere(origin, direction, end, shape.radius);
                    if (t >= 0.0f) best = std::min(best, t);
                }
                hit = best == std::numeric_limits<float>::max() ? -1.0f : best;
                break;
            }
        }
        if (hit < 0.0f || hit > maxDistance) return false;
        if (shape.kind != ColliderShape::Box) {
            static_cast<void>(signedDistance(shape, origin + direction * hit, &faces)); // the nearest face is the one that was hit
        }
        if (distance != nullptr) *distance = hit;
        if (normal != nullptr) *normal = faces;
        return true;
    }

    bool sweepVsShape(const Shape& shape, const Vec3& from, const Vec3& to, float radius, const Vec3& direction, float maxDistance, float* distance, Vec3* normal)
    {
        // The gap between the moving thing and the shape, along the move, is a convex function (it goes down and then up), and its slope where the thing is now is
        // how much the move points at the shape: the direction against the way the shape faces there. If that is not towards the shape the gap never closes: the
        // thing is moving along or away from it. Otherwise the gap cannot close before the tangent line says so, so that is how far it can safely go: the
        // gap divided by the slope, which is never less than the gap, and is a long way at a shallow angle.
        float travelled = 0.0f;
        for (int step = 0; step < tracingSteps; ++step) {
            const SegmentContact contact = segmentVsShape(shape, from + direction * travelled, to + direction * travelled);
            const float gap = contact.distance - radius;
            if (gap <= touching) {
                if (distance != nullptr) *distance = travelled;
                if (normal != nullptr) *normal = contact.normal;
                return true;
            }
            const float slope = dot(contact.normal, direction);
            if (slope >= 0.0f) return false;
            travelled += gap / -slope;
            if (travelled > maxDistance) return false;
        }
        // Still not touching after all those steps (a graze that numbers cannot settle): stop it here, to be sure it does not go through.
        const SegmentContact contact = segmentVsShape(shape, from + direction * travelled, to + direction * travelled);
        if (distance != nullptr) *distance = travelled;
        if (normal != nullptr) *normal = contact.normal;
        return true;
    }

} // Lens::Internal
