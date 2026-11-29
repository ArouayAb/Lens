#pragma once

#include <array>
#include <cstdint>
#include <lens/core/Math.hpp>
#include "engine/lighting/Lights.hpp"

namespace Lens::Internal {

    // The point lights that can reach each part of the picture, so that a pixel looks at a few lights and not at all of them.
    //
    // The picture is cut into a grid of 16 by 9 tiles (whatever its size in pixels). For every tile a **mask** has one bit for each light (128 bits: four words), set when the light's reach, seen from the camera,
    // overlaps the tile: the shader finds its tile from the pixel's place, and goes through the lights whose bit is set, in the order of FrameLights (nearest first). A mask holds every light there can be, so a
    // tile never leaves one out. (A list with a cap would cut the farthest lights of a busy tile, a different one as the camera moves, and the lights would pop.)
    //
    // The numbers must match TILES_X and TILES_Y in resources/shaders/include/frame.glsl.
    inline constexpr uint32_t lightTilesX = 16;
    inline constexpr uint32_t lightTilesY = 9;
    inline constexpr uint32_t lightTileCount = lightTilesX * lightTilesY;
    inline constexpr uint32_t lightsPerMaskWord = 32;
    inline constexpr uint32_t lightMaskWords = maxPointLights / lightsPerMaskWord;
    static_assert(maxPointLights % lightsPerMaskWord == 0, "the masks hold whole words of lights");
    inline constexpr uint32_t lightTileEnd = 255; // what lightTileEntry gives past the last light of a tile; no light has this number
    static_assert(maxPointLights < lightTileEnd, "a light's number is not the end mark");

    // The masks, as the shader reads them: four words (one uvec4) for a tile, the tiles from the top left, row by row; the bit `light % 32` of the word `light / 32`.
    struct LightTileData {
        uint32_t words[lightTileCount * lightMaskWords];
    };
    static_assert(sizeof(LightTileData) % 16 == 0, "the masks are uvec4s in the shader");

    // What building the masks found out, for whoever wants to know how busy the tiles are.
    struct LightTileStats {
        uint32_t mostWanted{0}; // the most lights that reach one tile: how many the busiest tile's loop in the shader goes through
    };

    // Fills `tiles` for the lights of a frame, seen through `view` and `projection` (a perspective projection as the engine makes them: Vulkan's clip space, y down). `nearPlane` is the
    // camera's. A light is put in every tile its sphere of reach can show in, and then some (the box around the sphere is projected, which is more than the sphere): never fewer, so a pixel
    // that the light reaches always has it in its mask. With `cullLights` false every light is in every mask: every pixel checks them all. With `stats`, says how busy the tiles were.
    void buildLightTiles(const FrameLights& lights, const Mat4& view, const Mat4& projection, float nearPlane, bool cullLights, LightTileData& tiles, LightTileStats* stats = nullptr);

    // The light numbers of one tile, as the shader reads them: the `slot`-th lowest light of its mask, or lightTileEnd when it has fewer. For tests and tools.
    [[nodiscard]] uint32_t lightTileEntry(const LightTileData& tiles, uint32_t tile, uint32_t slot);

} // Lens::Internal
