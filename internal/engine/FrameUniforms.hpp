#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/core/Math.hpp>
#include "engine/LightTiles.hpp"
#include "engine/Lights.hpp"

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
        Mat4 lightViewProjection;                     // world -> the shadow map of the directional light
        Vec4 shadowParams;                            // x: 1 with a shadow map, y: size of one pixel of it, z: depth bias, w: normal offset
        Vec4 cameraPosition;                          // xyz
        Vec4 environmentParams;                       // x: 1 with an environment, y: last level of the blurred cube, z: multiplies its light, w: 1 for a sky background
        Mat4 inverseViewProjection;                   // clip -> world, for the background
        Vec4 skyCoefficients[9];                      // the light of the sky: see SphericalHarmonics.hpp
        GpuPointLight pointLights[maxPointLights];
        LightTileData lightTiles;                     // which lights reach which part of the picture
    };
    static_assert(offsetof(FrameUniforms, lightDirection) == 128 && offsetof(FrameUniforms, lightColor) == 144 &&
                          offsetof(FrameUniforms, ambient) == 160 && offsetof(FrameUniforms, pointLightCount) == 176 &&
                          offsetof(FrameUniforms, lightViewProjection) == 192 && offsetof(FrameUniforms, shadowParams) == 256 &&
                          offsetof(FrameUniforms, cameraPosition) == 272 && offsetof(FrameUniforms, environmentParams) == 288 &&
                          offsetof(FrameUniforms, inverseViewProjection) == 304 && offsetof(FrameUniforms, skyCoefficients) == 368 &&
                          offsetof(FrameUniforms, pointLights) == 512 && offsetof(FrameUniforms, lightTiles) == 512 + 32 * maxPointLights,
                  "FrameUniforms must have the layout of FrameData in frame.glsl");
    static_assert(sizeof(FrameUniforms) == 512 + 32 * maxPointLights + sizeof(LightTileData), "FrameUniforms must have the size of FrameData in frame.glsl");

} // Lens::Internal
