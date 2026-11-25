#pragma once

#include <lens/lens.hpp>

namespace Collector {

    // The look of the game: one mesh and a handful of plain-coloured materials, created once and shared by every
    // entity. Materials are handles into the engine's assets, so copying a Palette is cheap and safe.
    struct Palette {
        Lens::MeshHandle cube;

        Lens::MaterialHandle floor;      // a two-tone grid
        Lens::MaterialHandle wall;
        Lens::MaterialHandle player;
        Lens::MaterialHandle playerHit;  // flashes while the player is protected after a hit
        Lens::MaterialHandle playerWon;
        Lens::MaterialHandle playerLost;
        Lens::MaterialHandle coin;
        Lens::MaterialHandle hazard;

        // Creates every material. Throws Lens::Error if the engine refuses one.
        [[nodiscard]] static Palette create(Lens::Assets& assets);
    };

} // Collector
