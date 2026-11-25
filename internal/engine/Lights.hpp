#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <lens/core/Math.hpp>
#include "engine/SceneImpl.hpp"

namespace Lens::Internal {

    // How many point lights the shader has room for. Must match MAX_POINT_LIGHTS in resources/shaders/include/frame.glsl.
    inline constexpr size_t maxPointLights = 16;

    // One point light as the shader reads it.
    struct GpuPointLight {
        Vec4 positionRadius; // xyz: where it is, w: how far it reaches
        Vec4 colorIntensity; // rgb: colour times intensity
    };
    static_assert(sizeof(GpuPointLight) == 32, "PointLight in frame.glsl is two vec4s");

    // All the lights of a frame, ready to be copied into the per-frame uniform buffer.
    struct FrameLights {
        Vec4 lightDirection;  // the directional light's direction, length 1; w unused
        Vec4 lightColor;      // its colour times intensity; w unused
        Vec4 ambient;         // rgb
        uint32_t pointLightCount{0};
        std::array<GpuPointLight, maxPointLights> pointLights{};
    };

    // Collects the lights of a scene: the first directional light (or the default one if there is none), the ambient light,
    // and the point lights closest to `cameraPosition`, at most maxPointLights of them. Lights with no brightness or no reach are
    // left out (they would not change the picture). Ties in distance are broken by entity, so the choice is always the same.
    [[nodiscard]] FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition);

} // Lens::Internal
