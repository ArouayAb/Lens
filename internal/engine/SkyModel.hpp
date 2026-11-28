#pragma once

#include <lens/assets/Assets.hpp>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // The light of a made-up sky (SkyDesc) in a direction of length 1 (y is up): a gradient from the horizon colour to the zenith colour above it
    // and to the ground colour below it, plus a soft glow around the direction of the sun. resources/shaders/envsky.frag has the same function, and a
    // test draws it on the GPU and compares.
    [[nodiscard]] Vec3 skyRadiance(const SkyDesc& sky, const Vec3& direction);

} // Lens::Internal
