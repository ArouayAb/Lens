#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Collector {

    // The keys that change the engine's settings while playing. They are developer shortcuts: they work only while the developer tools
    // are enabled (settings().developer.enabled), like the overlay key of the engine, and the engine lists them (see Game) only then too. The engine only provides the mechanism (apply, limit,
    // save, load); which key does what is the game's decision, so it lives here:
    //
    //   3  vsync: cycles through the modes this machine offers     4  window mode: windowed, borderless, fullscreen
    //   5  anisotropy ceiling for every texture: 1, 4, 16          6  size of the developer overlay's text
    //   7  anti-aliasing (MSAA): cycles through the sample counts this GPU supports
    //   9  debug shapes (the collision circles and the arena's bounds)
    //   F5 save the settings      F9 load them
    //
    // (F3, the developer overlay, is the one key the engine handles itself.)
    class SettingsKeys {
    public:
        // `settingsFile` is where F5 saves and F9 loads. Empty means there is no file: those two keys say so.
        SettingsKeys(Lens::Engine& engine, std::string settingsFile) : engine_(engine), settingsFile_(std::move(settingsFile)) {}

        // Call once per frame. Returns a sentence about what was done, or an empty string if no settings key was pressed.
        [[nodiscard]] std::string update();

        // 1 -> 4 -> 16 -> 1 (the engine limits it to what the GPU supports).
        [[nodiscard]] static float nextCeiling(float current);

        // 0.75 -> 1 -> 1.5 -> 2 -> 0.75 (the engine limits it too).
        [[nodiscard]] static float nextOverlayScale(float current);

    private:
        Lens::Engine& engine_;
        std::string settingsFile_;
    };

    // The folder where the player's settings of this game are kept: the user's settings folder, never the folder the program
    // was started from. Created if it does not exist. `fileName` is added to it.
    //   macOS: ~/Library/Application Support/Lens   Linux: $XDG_CONFIG_HOME/lens or ~/.config/lens   Windows: %APPDATA%/Lens
    [[nodiscard]] std::string userSettingsFile(const std::string& fileName);

} // Collector
