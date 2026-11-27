#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Collector {

    // The sounds of the game, loaded once and shared: a handle for each, into the engine's assets. Without an asset folder (a headless test, a game started with
    // `--assets ""`) there are none: every handle is invalid, and the game is silent. (See `assets/LICENSE.md` for where the sounds come from.)
    struct Sounds {
        Lens::SoundHandle coin;   // a coin is picked up
        Lens::SoundHandle hit;    // a hazard hurts the player
        Lens::SoundHandle win;    // every coin is collected
        Lens::SoundHandle lose;   // out of lives, or out of time
        Lens::SoundHandle crate;  // a crate knocks against something
        Lens::SoundHandle music;  // the background music, streamed from its file

        [[nodiscard]] bool available() const { return music.valid(); }

        // Loads every sound from `<assetDir>/sounds`; with an empty `assetDir` loads nothing. Throws Lens::Error if the engine cannot read a file.
        [[nodiscard]] static Sounds create(Lens::Assets& assets, const std::string& assetDir);

        // Plays a sound, once, if there is one (a silent game has no handles). The same in both ears.
        static void play(Lens::Audio& audio, Lens::SoundHandle sound, float volume = 1.0f);
    };

} // Collector
