#pragma once

#include <cstdint>
#include <lens/Settings.hpp>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // The curves (Lens::ToneMapper) that turn HDR light (linear, 0 to infinity) into what a screen shows (linear, 0 to 1). The shader (resources/
    // shaders/include/tonemap.glsl) has the same functions, and the numbers of the enum are what it is told; this is the version that is written
    // down in C++, so the curves can be tested with plain numbers, and so a test can check what the GPU draws against them.

    // One colour through a curve. Negative values are treated as 0.
    [[nodiscard]] Vec3 toneMap(const Vec3& color, ToneMapper mapper);

    // The factor that an exposure given in stops makes (2 to the power of it): +1 stop doubles the light.
    [[nodiscard]] float exposureFactor(float stops);

    // Linear light to an sRGB-encoded value, both 0 to 1 (what an sRGB image does when it stores a colour).
    [[nodiscard]] float linearToSrgb(float linear);

} // Lens::Internal
