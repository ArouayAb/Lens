#pragma once

#include <filesystem>
#include <string>

namespace Lens::Internal {

    // The folder where Lens keeps what belongs to the player and not to the game's files: the user's settings folder, never the folder the program was
    // started from. Created if it does not exist (if that fails, saving reports it, and loading finds no file).
    //   macOS: ~/Library/Application Support/Lens    Linux: $XDG_CONFIG_HOME/lens or ~/.config/lens    Windows: %APPDATA%/Lens
    [[nodiscard]] std::filesystem::path userSettingsDirectory();

    // The name of a game's settings file made from its title: lower case, letters and digits, other characters become '_', then "_settings.json"
    // ("Collector" -> "collector_settings.json", "My Game!" -> "my_game_settings.json").
    [[nodiscard]] std::string settingsFileNameFor(const std::string& title);

} // Lens::Internal
