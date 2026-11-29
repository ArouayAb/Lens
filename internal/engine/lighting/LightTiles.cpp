#include "engine/lighting/LightTiles.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace Lens::Internal {

    namespace {

        // The tiles (inclusive) that a light's reach can cover, as a rectangle.
        struct TileRect {
            uint32_t x0, y0, x1, y1;
            bool any;
        };

        constexpr TileRect everything{0, 0, lightTilesX - 1, lightTilesY - 1, true};
        constexpr TileRect nothing{0, 0, 0, 0, false};

        // The tile a place in the picture is in (the one on the right or below when it is on a border: a light that ends on a border counts as reaching the next tile, which is more than needed).
        uint32_t tileOf(float ndc, uint32_t tiles)
        {
            const float position = (ndc * 0.5f + 0.5f) * static_cast<float>(tiles);
            return static_cast<uint32_t>(std::clamp(std::floor(position), 0.0f, static_cast<float>(tiles - 1)));
        }

        TileRect rectOf(const GpuPointLight& light, const Mat4& view, const Mat4& projection, float nearPlane)
        {
            const Vec4 center = view * Vec4{light.positionRadius.x, light.positionRadius.y, light.positionRadius.z, 1.0f};
            const float radius = light.positionRadius.w;
            if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z) || !std::isfinite(radius)) return everything; // nothing to be sure of: every tile
            const float depth = -center.z; // how far in front of the camera (the camera looks down -z)
            if (depth + radius <= nearPlane) return nothing; // all of it is behind the camera or in front of the near plane
            if (depth - radius <= nearPlane) return everything; // it reaches the camera: it can be anywhere in the picture

            // The eight corners of the box around the sphere. All are in front of the near plane, so the divide by w is safe.
            float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
            for (int corner = 0; corner < 8; ++corner) {
                const Vec4 point{center.x + ((corner & 1) != 0 ? radius : -radius), center.y + ((corner & 2) != 0 ? radius : -radius), center.z + ((corner & 4) != 0 ? radius : -radius), 1.0f};
                const Vec4 clip = projection * point;
                if (!(clip.w > 0.0f)) return everything;
                const float x = clip.x / clip.w;
                const float y = clip.y / clip.w;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
            if (maxX < -1.0f || minX > 1.0f || maxY < -1.0f || minY > 1.0f) return nothing; // wholly outside the picture
            return {tileOf(minX, lightTilesX), tileOf(minY, lightTilesY), tileOf(maxX, lightTilesX), tileOf(maxY, lightTilesY), true};
        }

    } // namespace

    void buildLightTiles(const FrameLights& lights, const Mat4& view, const Mat4& projection, float nearPlane, bool cullLights, LightTileData& tiles, LightTileStats* stats)
    {
        std::memset(&tiles, 0, sizeof(tiles)); // no light reaches any tile until its bit is set
        for (uint32_t light = 0; light < lights.pointLightCount; ++light) {
            const TileRect rect = cullLights ? rectOf(lights.pointLights[light], view, projection, nearPlane) : everything;
            if (!rect.any) continue;
            const uint32_t word = light / lightsPerMaskWord;
            const uint32_t bit = 1u << (light % lightsPerMaskWord);
            for (uint32_t y = rect.y0; y <= rect.y1; ++y) {
                for (uint32_t x = rect.x0; x <= rect.x1; ++x) tiles.words[(y * lightTilesX + x) * lightMaskWords + word] |= bit;
            }
        }
        if (stats != nullptr) {
            *stats = {};
            for (uint32_t tile = 0; tile < lightTileCount; ++tile) {
                uint32_t wanted = 0;
                for (uint32_t word = 0; word < lightMaskWords; ++word) wanted += static_cast<uint32_t>(std::popcount(tiles.words[tile * lightMaskWords + word]));
                stats->mostWanted = std::max(stats->mostWanted, wanted);
            }
        }
    }

    uint32_t lightTileEntry(const LightTileData& tiles, uint32_t tile, uint32_t slot)
    {
        uint32_t seen = 0;
        for (uint32_t word = 0; word < lightMaskWords; ++word) {
            uint32_t bits = tiles.words[tile * lightMaskWords + word];
            while (bits != 0) {
                if (seen++ == slot) return word * lightsPerMaskWord + static_cast<uint32_t>(std::countr_zero(bits));
                bits &= bits - 1; // the lowest set bit is done
            }
        }
        return lightTileEnd;
    }

} // Lens::Internal
