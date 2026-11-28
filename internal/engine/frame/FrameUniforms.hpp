#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/core/Math.hpp>
#include "engine/lighting/LightTiles.hpp"
#include "engine/lighting/Lights.hpp"
#include "engine/geometry/ShadowMath.hpp"

namespace Lens::Internal {

    // Data that is the same for every object in a frame. Must match `FrameData` in resources/shaders/include/frame.glsl
    // (std140: every member starts on a multiple of 16 bytes, which these types do).
    struct FrameUniforms {
        Mat4 view;
        Mat4 projection;
        Vec4 lightDirection;                          // direction the directional light travels; w is unused
        Vec4 lightColor;                              // its colour times intensity
        Vec4 ambient;
        uint32_t pointLightCount;
        uint32_t screenWidth;                         // the picture's size in pixels: the shader finds its tile from them (counts.y and counts.z)
        uint32_t screenHeight;
        uint32_t padding;                             // the end of the uvec4 `counts` in the shader
        Mat4 lightViewProjection[maxShadowCascades];  // world -> the tile of each cascade of the sun's shadow map
        Vec4 cascadeSplits;                           // where each cascade ends: its distance in front of the camera
        Vec4 cascadeBlendStart;                       // where each starts to blend into the next (or into light)
        Vec4 cascadeParams[maxShadowCascades];        // x: depth bias, y: normal offset (world units), z: the size of one pixel of the map (0..1), w: how deep the cascade is in world units
        Vec4 cascadeAtlas[maxShadowCascades];         // xy: where the tile starts in the map (0..1), z: how much of the map it is across, w: how much of the world one pixel covers
        Vec4 shadowParams;                            // x: how many cascades there are (0: nothing is in shadow), y: the tangent of half the sun's size in the sky
        Vec4 cameraPosition;                          // xyz
        Vec4 environmentParams;                       // x: 1 with an environment, y: last level of the blurred cube, z: multiplies its light, w: 1 for a sky background
        Mat4 inverseViewProjection;                   // clip -> world, for the background
        Vec4 skyCoefficients[9];                      // the light of the sky: see SphericalHarmonics.hpp
        Vec4 probeMin;                                // xyz: the corner of the light probe volume with the least coordinates, w: its intensity
        Vec4 probeSize;                               // xyz: its size
        Vec4 probeCounts;                             // xyz: probes along each axis, w: 1 when there are probes to use
        Vec4 fogColor;                                // rgb
        Vec4 fogParams;                               // x: the density (0: no fog), y: where it starts, z: the height falloff
        GpuPointLight pointLights[maxPointLights];
        LightTileData lightTiles;                     // which lights reach which part of the picture
        Mat4 previousViewProjection;                  // last frame's projection times view, without the shift of temporal anti-aliasing: where things were
        Vec4 motionParams;                            // xy: the shift of this frame's projection in clip space (the velocity takes it out), zw unused
    };
    static_assert(offsetof(FrameUniforms, lightDirection) == 128 && offsetof(FrameUniforms, lightColor) == 144 &&
                          offsetof(FrameUniforms, ambient) == 160 && offsetof(FrameUniforms, pointLightCount) == 176 &&
                          offsetof(FrameUniforms, lightViewProjection) == 192 && offsetof(FrameUniforms, cascadeSplits) == 448 &&
                          offsetof(FrameUniforms, cascadeBlendStart) == 464 && offsetof(FrameUniforms, cascadeParams) == 480 &&
                          offsetof(FrameUniforms, cascadeAtlas) == 544 && offsetof(FrameUniforms, shadowParams) == 608 &&
                          offsetof(FrameUniforms, cameraPosition) == 624 && offsetof(FrameUniforms, environmentParams) == 640 &&
                          offsetof(FrameUniforms, inverseViewProjection) == 656 && offsetof(FrameUniforms, skyCoefficients) == 720 &&
                          offsetof(FrameUniforms, probeMin) == 864 && offsetof(FrameUniforms, probeSize) == 880 && offsetof(FrameUniforms, probeCounts) == 896 &&
                          offsetof(FrameUniforms, fogColor) == 912 && offsetof(FrameUniforms, fogParams) == 928 &&
                          offsetof(FrameUniforms, pointLights) == 944 && offsetof(FrameUniforms, lightTiles) == 944 + 48 * maxPointLights &&
                          offsetof(FrameUniforms, previousViewProjection) == 944 + 48 * maxPointLights + sizeof(LightTileData) &&
                          offsetof(FrameUniforms, motionParams) == 944 + 48 * maxPointLights + sizeof(LightTileData) + 64,
                  "FrameUniforms must have the layout of FrameData in frame.glsl");
    static_assert(sizeof(FrameUniforms) == 944 + 48 * maxPointLights + sizeof(LightTileData) + 80, "FrameUniforms must have the size of FrameData in frame.glsl");

} // Lens::Internal
