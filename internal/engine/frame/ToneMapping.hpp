#pragma once

#include <cstdint>
#include <lens/app/Settings.hpp>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // The curves (Lens::ToneMapper) that turn HDR light (linear, 0 to infinity) into what a screen shows (linear, 0 to 1). The shader (resources/
    // shaders/include/tonemap.glsl) has the same functions, and the numbers of the enum are what it is told; this is the version that is written
    // down in C++, so the curves can be tested with plain numbers, and so a test can check what the GPU draws against them.

    // One colour through a curve. Negative values are treated as 0.
    [[nodiscard]] Vec3 toneMap(const Vec3& color, ToneMapper mapper);

    // The look of the picture after the curve: the numbers of the colour grading and the vignette (GraphicsSettings has them as settings). Every neutral number (1, 1, 0, 0) does nothing at all.
    struct ColorGrade {
        float contrast{1.0f};       // around the middle grey: more pushes light and dark apart
        float saturation{1.0f};     // 0 is grey, 1 as it is, 2 twice as vivid
        float warmth{0.0f};         // -1 cool (blue) to 1 warm (orange)
        float vignette{0.0f};       // how dark the corners get, 0 to 1
        float vignetteRadius{0.5f}; // how far from the middle it starts: 0 (the middle) to 1 (the corners)
        friend constexpr bool operator==(const ColorGrade&, const ColorGrade&) = default;
    };

    // The middle grey that the contrast turns around (after the curve).
    inline constexpr float gradePivot = 0.18f;

    // One colour, already through the curve (0 to 1, linear), graded: warmth, then saturation, then contrast, then cut to 0 to 1. The shader (include/tonemap.glsl) does the same.
    [[nodiscard]] Vec3 colorGrade(const Vec3& color, const ColorGrade& grade);

    // How much of the light is left at a place of the picture (`u` and `v` from 0 to 1, from the top left): 1 in the middle, down to 1 - vignette at the corners.
    [[nodiscard]] float vignetteFactor(float u, float v, const ColorGrade& grade);

    // The factor that an exposure given in stops makes (2 to the power of it): +1 stop doubles the light.
    [[nodiscard]] float exposureFactor(float stops);

    // Linear light to an sRGB-encoded value, both 0 to 1 (what an sRGB image does when it stores a colour).
    [[nodiscard]] float linearToSrgb(float linear);

} // Lens::Internal
