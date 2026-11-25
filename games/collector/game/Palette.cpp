#include "Palette.hpp"

#include <vector>

namespace Collector {

    namespace {

        using Lens::Color;

        Lens::MaterialHandle checked(Lens::MaterialHandle handle)
        {
            if (!handle.valid()) {
                throw Lens::Error(Lens::lastError());
            }
            return handle;
        }

        // A 1x1 image is enough for a single colour.
        Lens::MaterialHandle solid(Lens::Assets& assets, const Color& color, const char* name)
        {
            const auto bytes = color.toBytes();
            return checked(assets.createMaterial(1, 1, bytes.data(), name));
        }

        // A square image of alternating cells, used as a grid on the floor.
        Lens::MaterialHandle grid(Lens::Assets& assets, const Color& a, const Color& b, uint32_t cells, const char* name)
        {
            constexpr uint32_t cellPixels = 8;
            const uint32_t size = cells * cellPixels;
            std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);
            for (uint32_t y = 0; y < size; ++y) {
                for (uint32_t x = 0; x < size; ++x) {
                    const bool first = ((x / cellPixels) + (y / cellPixels)) % 2 == 0;
                    const auto bytes = (first ? a : b).toBytes();
                    const size_t offset = (static_cast<size_t>(y) * size + x) * 4;
                    for (size_t channel = 0; channel < 4; ++channel) {
                        pixels[offset + channel] = bytes[channel];
                    }
                }
            }
            return checked(assets.createMaterial(size, size, pixels.data(), name));
        }

    } // namespace

    Palette Palette::create(Lens::Assets& assets, const std::string& assetDir)
    {
        Palette palette;
        palette.cube = assets.cube();
        if (assetDir.empty()) {
            palette.floor = grid(assets, Color::fromHex(0x2B3A4A), Color::fromHex(0x34465A), static_cast<uint32_t>(floorTileSize), "collector.floor"); // one cell per unit
        } else {
            // Mipmaps and anisotropic filtering are on by default, which keeps the tiles sharp and calm far away.
            palette.floor = checked(assets.loadMaterial((assetDir + "/floor.jpg").c_str(), "collector.floor"));
        }
        palette.wall = solid(assets, Color::fromHex(0x6B7787), "collector.wall");
        palette.player = solid(assets, Color::fromHex(0x2EC4B6), "collector.player");
        palette.playerHit = solid(assets, Color::fromHex(0xFFFFFF), "collector.player.hit");
        palette.playerWon = solid(assets, Color::fromHex(0x7BE04F), "collector.player.won");
        palette.playerLost = solid(assets, Color::fromHex(0x6A6A6A), "collector.player.lost");
        palette.coin = solid(assets, Color::fromHex(0xFFC93C), "collector.coin");
        palette.hazard = solid(assets, Color::fromHex(0xE63946), "collector.hazard");
        return palette;
    }

} // Collector
