#pragma once

#include <lens/app/Settings.hpp>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>

namespace Lens::Internal {

    class ActionsImpl;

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
    // loadSettingsFile only changes what the file contains; see loadSettings in lens/app/Settings.hpp for the rules. With `actions`, the player's bindings of
    // the file ("input": { "bindings": ... }) are given to the actions, and saving writes the ones that differ from the defaults.
    void loadSettingsFile(const std::filesystem::path& path, EngineSettings& settings, ActionsImpl* actions = nullptr);
    void saveSettingsFile(const std::filesystem::path& path, const EngineSettings& settings, const ActionsImpl* actions = nullptr);

    // Applies the keys of a settings object ({ "graphics": {...}, "developer": {...} }), the same format as a settings file, on top of `settings`:
    // what the object leaves out keeps its value. Used for the settings file and for the settings inside a project file.
    void applySettingsJson(const nlohmann::json& root, EngineSettings& settings);

    // The settings as a settings file writes them ({ "graphics": {...}, "input": {...}, ... }), without the player's key bindings.
    [[nodiscard]] nlohmann::json settingsToJson(const EngineSettings& settings);

    inline constexpr int settingsFileVersion = 1;

} // Lens::Internal
