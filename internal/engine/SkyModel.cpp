#include "engine/SkyModel.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    Vec3 skyRadiance(const SkyDesc& sky, const Vec3& direction)
    {
        LENS_LOG_BEGIN(trace, "skyRadiance", sky, direction);
        const float up = std::clamp(direction.y, -1.0f, 1.0f);
        const Vec3 horizon{sky.horizon.r, sky.horizon.g, sky.horizon.b};
        const Vec3 zenith{sky.zenith.r, sky.zenith.g, sky.zenith.b};
        const Vec3 ground{sky.ground.r, sky.ground.g, sky.ground.b};
        const float t = std::sqrt(std::abs(up)); // quickly leaves the horizon colour, slowly reaches the top and the bottom
        Vec3 color = up >= 0.0f ? horizon + (zenith - horizon) * t : horizon + (ground - horizon) * t;

        if (sky.sunGlowStrength > 0.0f && length(sky.sunDirection) > 1e-6f) {
            const Vec3 towardsSun = normalize(sky.sunDirection) * -1.0f;
            const float alignment = std::max(dot(direction, towardsSun), 0.0f);
            const float glow = std::pow(alignment, 8.0f) * sky.sunGlowStrength;
            color = color + Vec3{sky.sunGlow.r, sky.sunGlow.g, sky.sunGlow.b} * glow;
        }
        LENS_RETURN(trace, "skyRadiance", color * sky.intensity);
    }

} // Lens::Internal
