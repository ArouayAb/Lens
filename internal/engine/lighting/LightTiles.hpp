#pragma once

#include <cstdint>
#include <lens/core/Math.hpp>
#include "engine/lighting/Lights.hpp"

namespace Lens::Internal {

    // The point lights that can reach each part of the picture, so that a pixel looks at a few lights and not at all of them.
    //
    // The picture is cut into a grid of 16 by 9 tiles (whatever its size in pixels). For every tile the list holds the lights whose reach, seen from the camera, overlaps the tile: the
    // shader finds its tile from the pixel's place, and goes through that tile's list only. A list holds at most 32 lights; the lights are put in nearest first (the order of FrameLights), so
    // a tile that more lights than that reach keeps the 32 nearest to the camera. A list is made of the lights' numbers, one byte each, and ends with 255 when it is not full.
    //
    // The numbers must match TILES_X, TILES_Y and TILE_SLOTS in resources/shaders/include/frame.glsl.
    inline constexpr uint32_t lightTilesX = 16;
    inline constexpr uint32_t lightTilesY = 9;
    inline constexpr uint32_t lightTileSlots = 32;
    inline constexpr uint32_t lightTileCount = lightTilesX * lightTilesY;
    inline constexpr uint32_t lightTileEnd = 255; // ends a list that is not full; no light has this number
    static_assert(maxPointLights < lightTileEnd, "a light's number must fit in a byte and not be the end mark");

    // The lists, as the shader reads them: 4 bytes in a word, 8 words (32 slots) for a tile, the tiles from the top left, row by row.
    struct LightTileData {
        uint32_t words[lightTileCount * lightTileSlots / 4];
    };
    static_assert(sizeof(LightTileData) % 16 == 0, "the lists are uvec4s in the shader");

    // Fills `tiles` for the lights of a frame, seen through `view` and `projection` (a perspective projection as the engine makes them: Vulkan's clip space, y down). `nearPlane` is the
    // camera's. A light is put in every tile its sphere of reach can show in, and then some (the box around the sphere is projected, which is more than the sphere): never fewer, so a pixel
    // that the light reaches always has it in its list. With `cullLights` false every light is put in every tile (the nearest 32 fill the lists): the picture a pixel checks them all.
    void buildLightTiles(const FrameLights& lights, const Mat4& view, const Mat4& projection, float nearPlane, bool cullLights, LightTileData& tiles);

    // The light numbers in the list of one tile, as the shader reads them: in order, up to the end mark or the 32nd. For tests and tools.
    [[nodiscard]] uint32_t lightTileEntry(const LightTileData& tiles, uint32_t tile, uint32_t slot);

} // Lens::Internal
