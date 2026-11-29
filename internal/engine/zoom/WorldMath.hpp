#pragma once

#include <optional>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // A box in the world, with its sides along the axes.
    struct WorldBox {
        Vec3 min;
        Vec3 max;
    };

    // The box that holds the eight corners of `box` moved by `matrix` (a turned box is held by a bigger one).
    [[nodiscard]] WorldBox transformedBox(const WorldBox& box, const Mat4& matrix);

    // The distance between a point and a box: 0 inside or on it.
    [[nodiscard]] float distanceToBox(const Vec3& point, const WorldBox& box);

    // Whether two boxes touch or overlap.
    [[nodiscard]] bool boxesTouch(const WorldBox& a, const WorldBox& b);

    // How far along the ray (from `origin`, going `direction`, which need not be a unit vector) the box is hit first, or none: the ray starts inside the box (0), misses it, or the box is behind.
    [[nodiscard]] std::optional<float> rayHitsBox(const Vec3& origin, const Vec3& direction, const WorldBox& box);

} // Lens::Internal
