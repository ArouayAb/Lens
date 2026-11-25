#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Collector {

    // The look of the game: one mesh and a handful of plain-coloured materials, created once and shared by every
    // entity. Materials are handles into the engine's assets, so copying a Palette is cheap and safe.
    struct Palette {
        // How big one repeat of the floor picture is on the ground, in world units (one picture of paving stones).
        static constexpr float floorTileSize = 6.0f;

        Lens::MeshHandle cube;

        Lens::MaterialHandle floor;      // a tiled picture: `floor.jpg` from the asset folder, or a plain two-tone grid
        Lens::MaterialHandle wall;
        Lens::MaterialHandle player;
        Lens::MaterialHandle playerHit;  // flashes while the player is protected after a hit
        Lens::MaterialHandle playerWon;
        Lens::MaterialHandle playerLost;
        Lens::MaterialHandle coin;
        Lens::MaterialHandle hazard;

        // Creates every material. The floor texture is loaded from `<assetDir>/floor.jpg`; with an empty `assetDir` a
        // plain grid is generated instead, so the game also runs without its asset folder.
        // Throws Lens::Error if the engine refuses a material or the texture file cannot be read.
        [[nodiscard]] static Palette create(Lens::Assets& assets, const std::string& assetDir);
    };

} // Collector
