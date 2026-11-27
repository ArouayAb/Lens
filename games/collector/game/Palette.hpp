#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Collector {

    // The look of the game: one mesh and a handful of plain-coloured materials, created once and shared by every
    // entity. Materials are handles into the engine's assets, so copying a Palette is cheap and safe.
    struct Palette {
        // How big one repeat of the floor picture is on the ground, in world units (one picture of paving stones).
        static constexpr float floorTileSize = 6.0f;
        // The same for the walls: one picture of stone blocks every this many units, along the wall and up it.
        static constexpr float wallTileSize = 3.0f;

        Lens::MeshHandle cube;
        bool fromFiles{false}; // the pictures and models come from the asset folder (false: plain colours and the cube)

        Lens::MaterialHandle floor;      // a tiled picture: `floor.jpg` from the asset folder, or a plain two-tone grid
        Lens::MaterialHandle wall;
        Lens::MaterialHandle player;
        Lens::MaterialHandle playerHit;  // flashes while the player is protected after a hit
        Lens::MaterialHandle playerWon;
        Lens::MaterialHandle playerLost;
        Lens::MaterialHandle coin;
        Lens::MaterialHandle hazard;

        // The models of the game objects, loaded from `<assetDir>/models`. Invalid without an asset folder: the world then makes its
        // objects from the cube and the plain materials above.
        Lens::ModelHandle coinModel;
        Lens::ModelHandle hazardModel;
        Lens::ModelHandle playerModel;   // a glowing core (part 0, the part that changes colour) inside a glass shell

        // Creates every material and loads the models. The floor and the walls get their pictures (colour, normal map, roughness, occlusion)
        // from `<assetDir>/textures`, the objects their models from `<assetDir>/models`; with an empty `assetDir` a plain grid and plain
        // colours are made instead, so the game also runs without its asset folder.
        // Throws Lens::Error if the engine refuses a material or a file cannot be read.
        [[nodiscard]] static Palette create(Lens::Assets& assets, const std::string& assetDir);
    };

} // Collector
