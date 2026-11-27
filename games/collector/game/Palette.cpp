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

        // A single colour with a material around it: how metallic and rough it is, and a glow of its own (linear light, black for none).
        Lens::MaterialHandle surface(Lens::Assets& assets, const Color& color, float metallic, float roughness, const Color& glow, const char* name)
        {
            const auto bytes = color.toBytes();
            Lens::TextureOptions options;
            options.mipmaps = false; // one pixel
            Lens::MaterialDesc desc;
            desc.baseColorTexture = assets.createTexture(1, 1, bytes.data(), Lens::ColorSpace::Srgb, nullptr, options);
            if (!desc.baseColorTexture.valid()) throw Lens::Error(Lens::lastError());
            desc.metallic = metallic;
            desc.roughness = roughness;
            desc.emissive = glow;
            return checked(assets.createMaterial(desc, name));
        }

        // A dark surface that gives off light of its own colour.
        Lens::MaterialHandle glowing(Lens::Assets& assets, const Color& base, const Color& light, const char* name)
        {
            Lens::MaterialDesc desc;
            desc.baseColor = base;
            desc.roughness = 0.3f;
            desc.emissive = light;
            return checked(assets.createMaterial(desc, name));
        }

        // A material from pictures in the asset folder: `<prefix>_color.jpg` (sRGB) and, when listed, the data maps next to it.
        Lens::TextureHandle picture(Lens::Assets& assets, const std::string& assetDir, const std::string& file, Lens::ColorSpace space)
        {
            const Lens::TextureHandle handle = assets.loadTexture((assetDir + "/textures/" + file).c_str(), space, file.c_str());
            if (!handle.valid()) {
                throw Lens::Error(Lens::lastError());
            }
            return handle;
        }

        Lens::ModelHandle model(Lens::Assets& assets, const std::string& assetDir, const char* file)
        {
            const Lens::ModelHandle handle = assets.loadModel((assetDir + "/models/" + file).c_str());
            if (!handle.valid()) {
                throw Lens::Error(Lens::lastError());
            }
            return handle;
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

    std::vector<PaletteFile> Palette::files(const std::string& assetDir)
    {
        if (assetDir.empty()) return {};
        using Lens::ColorSpace;
        const auto texture = [&](const char* file, ColorSpace space) { return PaletteFile{assetDir + "/textures/" + file, file, false, space}; };
        const auto model = [&](const char* file) { return PaletteFile{assetDir + "/models/" + file, {}, true, ColorSpace::Srgb}; };
        return {texture("floor_color.jpg", ColorSpace::Srgb),       texture("floor_normal.jpg", ColorSpace::Linear),    texture("floor_roughness.jpg", ColorSpace::Linear),
                texture("wall_color.jpg", ColorSpace::Srgb),        texture("wall_normal.jpg", ColorSpace::Linear),     texture("wall_roughness.jpg", ColorSpace::Linear),
                texture("wall_occlusion.jpg", ColorSpace::Linear),  model("coin.glb"),                                  model("hazard.glb"),
                model("player.glb")};
    }

    Palette Palette::create(Lens::Assets& assets, const std::string& assetDir)
    {
        Palette palette;
        palette.cube = assets.cube();
        if (assetDir.empty()) {
            palette.floor = grid(assets, Color::fromHex(0x2B3A4A), Color::fromHex(0x34465A), static_cast<uint32_t>(floorTileSize), "collector.floor"); // one cell per unit
        } else {
            // Mipmaps and anisotropic filtering are on by default, which keeps the tiles sharp and calm far away.
            Lens::MaterialDesc floor;
            floor.baseColorTexture = picture(assets, assetDir, "floor_color.jpg", Lens::ColorSpace::Srgb);
            floor.normalTexture = picture(assets, assetDir, "floor_normal.jpg", Lens::ColorSpace::Linear);
            floor.metallicRoughnessTexture = picture(assets, assetDir, "floor_roughness.jpg", Lens::ColorSpace::Linear); // grey: used for roughness
            palette.floor = checked(assets.createMaterial(floor, "collector.floor"));

            Lens::MaterialDesc wall;
            wall.baseColorTexture = picture(assets, assetDir, "wall_color.jpg", Lens::ColorSpace::Srgb);
            wall.normalTexture = picture(assets, assetDir, "wall_normal.jpg", Lens::ColorSpace::Linear);
            wall.metallicRoughnessTexture = picture(assets, assetDir, "wall_roughness.jpg", Lens::ColorSpace::Linear);
            wall.occlusionTexture = picture(assets, assetDir, "wall_occlusion.jpg", Lens::ColorSpace::Linear);
            wall.roughness = 1.0f;
            palette.wall = checked(assets.createMaterial(wall, "collector.wall"));

            palette.fromFiles = true;
            palette.coinModel = model(assets, assetDir, "coin.glb");
            palette.hazardModel = model(assets, assetDir, "hazard.glb");
            palette.playerModel = model(assets, assetDir, "player.glb");
        }
        if (assetDir.empty()) {
            palette.wall = solid(assets, Color::fromHex(0x6B7787), "collector.wall");
        }
        if (palette.playerModel.valid()) {
            // The orb's core has its own light, so its states are lights of other colours (brighter than the screen can show: they saturate).
            palette.player = assets.modelPart(palette.playerModel, 0).material;
            const Color dark{0.05f, 0.05f, 0.05f};
            palette.playerHit = glowing(assets, dark, {3.0f, 3.0f, 3.0f}, "collector.player.hit");
            palette.playerWon = glowing(assets, dark, {0.6f, 2.6f, 0.4f}, "collector.player.won");
            palette.playerLost = glowing(assets, dark, {0.2f, 0.2f, 0.2f}, "collector.player.lost");
        } else {
            palette.player = solid(assets, Color::fromHex(0x2EC4B6), "collector.player");
            palette.playerHit = solid(assets, Color::fromHex(0xFFFFFF), "collector.player.hit");
            palette.playerWon = solid(assets, Color::fromHex(0x7BE04F), "collector.player.won");
            palette.playerLost = solid(assets, Color::fromHex(0x6A6A6A), "collector.player.lost");
        }
        // Coins are gold and half metal, with a glow of their own (a full metal would be dark: there is no environment to reflect yet); hazards glow a little by themselves, so they stay readable in the dark corners.
        palette.coin = surface(assets, Color::fromHex(0xFFC93C), 0.5f, 0.35f, {0.35f, 0.22f, 0.02f}, "collector.coin");
        palette.hazard = surface(assets, Color::fromHex(0xE63946), 0.0f, 0.6f, {0.25f, 0.02f, 0.03f}, "collector.hazard");
        return palette;
    }

} // Collector
