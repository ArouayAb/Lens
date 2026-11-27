#pragma once

#include <algorithm>
#include <cmath>
#include <lens/core/Math.hpp>

// Small helpers for a game on a flat ground (X and Z). What touches what is the engine's business: colliders and Physics.

namespace Collector {

    // Looks at a 3D position from above.
    [[nodiscard]] constexpr Lens::Vec2 groundPosition(const Lens::Vec3& position)
    {
        return {position.x, position.z};
    }

    // A triangle wave: 0 -> 1 -> 0 -> 1 ... with a period of 2. Moves something back and forth at constant speed.
    [[nodiscard]] inline float pingPong(float t)
    {
        float wrapped = std::fmod(t, 2.0f);
        if (wrapped < 0.0f) wrapped += 2.0f;
        return wrapped <= 1.0f ? wrapped : 2.0f - wrapped;
    }

} // Collector
