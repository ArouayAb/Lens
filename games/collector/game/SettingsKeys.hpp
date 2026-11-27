#pragma once

#include <lens/lens.hpp>
#include <string>

namespace Collector {

    // The keys that change the engine's settings while playing. They are developer shortcuts: they work only while the developer tools
    // are enabled (settings().developer.enabled), like the overlay key of the engine, and the engine lists them (see Round) only then too. The engine only provides the mechanism (apply, limit,
    // save, load); which key does what is the game's decision, so it lives here:
    //
    //   3  vsync: cycles through the modes this machine offers     4  window mode: windowed, borderless, fullscreen
    //   5  anisotropy ceiling for every texture: 1, 4, 16          6  size of the developer overlay's text
    //   7  anti-aliasing (MSAA): cycles through the sample counts this GPU supports
    //   1  shadows of the sun: off, low, medium, high
    //   2  HDR on/off (off: light above 1 is cut off, like before HDR)
    //   F6 the sky around the arena (image-based lighting): on/off. Off, the ambient colour lights things and the background is plain
    //   8  exposure, in stops: -2, -1, 0, +1, +2                   0  tone mapping: ACES, Reinhard, Neutral, Linear (cut at 1)
    //   9  debug shapes (the collision circles and the arena's bounds)
    //   F4 ambient occlusion (the ambient light is dimmer in creases and under things) on/off
    //   F2 global illumination (light that bounces off what is on the screen) on/off
    //   F8 temporal anti-aliasing on/off   F10 motion blur on/off   F11 reflections (in screen space) on/off
    //   F12 the fog of the arena on/off (the fog is a part of the scene, not a setting: it is not in the settings file)
    //   F7 the volume of everything: 0%, 25%, 50%, 75%, 100%
    //   F5 save the settings      F9 load them
    //
    // (F3, the developer overlay, is the one key the engine handles itself.)
    class SettingsKeys {
    public:
        // F5 saves and F9 loads the engine's settings file (EngineConfig::settingsFile, which the project and the player decide). An engine without one:
        // those two keys say so.
        explicit SettingsKeys(Lens::Engine& engine) : engine_(engine) {}

        // Call once per frame. Returns a sentence about what was done, or an empty string if no settings key was pressed.
        [[nodiscard]] std::string update();

        // 1 -> 4 -> 16 -> 1 (the engine limits it to what the GPU supports).
        [[nodiscard]] static float nextCeiling(float current);

        // 0.75 -> 1 -> 1.5 -> 2 -> 0.75 (the engine limits it too).
        [[nodiscard]] static float nextOverlayScale(float current);

        // 0 -> 0.25 -> 0.5 -> 0.75 -> 1 -> 0 (the master volume).
        [[nodiscard]] static float nextVolume(float current);

        // -2 -> -1 -> 0 -> 1 -> 2 -> -2 (stops of exposure; the engine limits it too).
        [[nodiscard]] static float nextExposure(float current);

    private:
        Lens::Engine& engine_;
        Lens::Fog offFog_; // the fog as it was when it was turned off (no density: it was never on)
    };

} // Collector
