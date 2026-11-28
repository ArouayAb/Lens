#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <lens/core/Math.hpp>
#include <vector>
#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    // How many lights, point and spot together, the shader has room for (the nearest to the camera are the ones used). Must match MAX_POINT_LIGHTS in resources/shaders/include/frame.glsl.
    inline constexpr size_t maxPointLights = 128;

    // One light as the shader reads it, a point light or a spot light (a point light has no cone: its `spot.w` is -2).
    struct GpuPointLight {
        Vec4 positionRadius; // xyz: where it is, w: how far it reaches
        Vec4 colorIntensity; // rgb: colour times intensity, w: the cosine of the inner half angle of a spot light
        Vec4 spot;           // xyz: the way a spot light points (length 1), w: the cosine of its outer half angle; -2 for a point light
    };
    static_assert(sizeof(GpuPointLight) == 48, "PointLight in frame.glsl is three vec4s");

    // What `spot.w` is for a light that has no cone.
    inline constexpr float noCone = -2.0f;

    // All the lights of a frame, ready to be copied into the per-frame uniform buffer.
    struct FrameLights {
        Vec4 lightDirection;  // the directional light's direction, length 1; w unused
        Vec4 lightColor;      // its colour times intensity; w unused
        Vec4 ambient;         // rgb
        uint32_t pointLightCount{0};
        std::array<GpuPointLight, maxPointLights> pointLights{};
    };

    // A point light that may be one of the nearest, with what it takes to choose between lights.
    struct LightCandidate {
        float importance;      // how much of the picture the light can matter to: brighter, bigger and nearer is more (see gatherLights)
        float distanceSquared;
        uint32_t entity;
        GpuPointLight light;
    };

    // Collects the lights of a scene: the first directional light (or the default one if there is none), the ambient light,
    // and, of the point and spot lights, the maxPointLights that matter most to the picture (a light's brightness times the area it reaches over its distance to the camera, so a big lamp a little farther beats a dim candle at the door), listed nearest first. Lights with no brightness or no reach are
    // left out (they would not change the picture). Ties in distance are broken by entity, so the choice is always the same. Only the nearest are put in order, so a scene with a thousand
    // lights costs a pass over them and not a sort of them.
    //
    // The version with a `scratch` list works in it, and the list keeps its room from one call to the next: a frame that gathers its lights every time allocates only the first time. The
    // other makes its own.
    // How much a light can matter to the picture: its brightness (in luminance) times the square of its reach, over the square of its distance to the camera (and one, so that a light at the camera is
    // not infinite). Equal lights rank by distance.
    [[nodiscard]] float lightImportance(const Vec3& colour, float radius, float distanceSquared);

    // After it, `scratch` holds the kept lights first (nearest first) and the lights left out after them, the most important of those at position maxPointLights (LightRecords relies on it).
    [[nodiscard]] FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition, std::vector<LightCandidate>& scratch);
    [[nodiscard]] FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition);

} // Lens::Internal
