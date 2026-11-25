#pragma once

#include <lens/Settings.hpp>
#include <filesystem>

namespace Lens::Internal {

    // The overlay can be made half as big, or four times as big.
    inline constexpr float minimumOverlayScale = 0.5f;
    inline constexpr float maximumOverlayScale = 4.0f;

    // The smallest window the engine accepts, and the largest.
    inline constexpr int minimumWindowSide = 160;
    inline constexpr int maximumWindowSide = 16384;

    // Limits settings to what the machine supports: a vsync mode it does not offer, a window mode it does not offer (Fullscreen
    // becomes Borderless where that is available, because it is the closest thing; anything else becomes Windowed), a window size or an
    // anisotropy outside the possible range. `*adjusted` becomes true if anything had to change.
    [[nodiscard]] EngineSettings clampSettings(const EngineSettings& wanted, const Capabilities& capabilities, bool* adjusted);

    // Reads and writes the settings file. Throw std::runtime_error with the file name on failure.
    // loadSettingsFile only changes what the file contains; see loadSettings in lens/Settings.hpp for the rules.
    void loadSettingsFile(const std::filesystem::path& path, EngineSettings& settings);
    void saveSettingsFile(const std::filesystem::path& path, const EngineSettings& settings);

    inline constexpr int settingsFileVersion = 1;

} // Lens::Internal
