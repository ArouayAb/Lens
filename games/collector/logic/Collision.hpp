#pragma once

#include <algorithm>
#include <cmath>
#include <lens/core/Math.hpp>

// The game happens on a flat ground, so collisions are circles on the ground plane (X and Z); height is ignored.

namespace Collector {

    struct Circle {
        Lens::Vec2 center;
        float radius{0.0f};
    };

    // Looks at a 3D position from above.
    [[nodiscard]] constexpr Lens::Vec2 groundPosition(const Lens::Vec3& position)
    {
        return {position.x, position.z};
    }

    [[nodiscard]] constexpr bool overlaps(const Circle& a, const Circle& b)
    {
        const float reach = a.radius + b.radius;
        return lengthSquared(a.center - b.center) <= reach * reach;
    }

    // Keeps a circle inside the square arena [-halfExtent, halfExtent] on both axes.
    [[nodiscard]] constexpr Lens::Vec2 clampToArena(const Lens::Vec2& position, float halfExtent, float radius)
    {
        const float limit = halfExtent - radius;
        return {std::clamp(position.x, -limit, limit), std::clamp(position.y, -limit, limit)};
    }

    // A triangle wave: 0 -> 1 -> 0 -> 1 ... with a period of 2. Moves something back and forth at constant speed.
    [[nodiscard]] inline float pingPong(float t)
    {
        float wrapped = std::fmod(t, 2.0f);
        if (wrapped < 0.0f) wrapped += 2.0f;
        return wrapped <= 1.0f ? wrapped : 2.0f - wrapped;
    }

} // Collector
