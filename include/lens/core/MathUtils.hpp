#pragma once

#include <algorithm>
#include <cmath>

namespace Lens {

    // Linear interpolation: t = 0 gives a, t = 1 gives b.
    template<typename T>
    [[nodiscard]] constexpr T lerp(const T& a, const T& b, float t)
    {
        return a + (b - a) * t;
    }

    // Floats are rarely exactly equal after calculations; compare with a tolerance instead.
    [[nodiscard]] inline bool approxEqual(float a, float b, float tolerance = 1e-5f)
    {
        return std::fabs(a - b) <= tolerance * std::max({1.0f, std::fabs(a), std::fabs(b)});
    }

} // Lens
