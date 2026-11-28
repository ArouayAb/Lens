#pragma once

#include <filesystem>
#include <lens/app/Settings.hpp>
#include <optional>
#include <string>

namespace Lens::Internal {

    // What a game says about itself in its project file (lens.json): the things that are configured, not programmed.
    //
    //   {
    //     "title": "Collector",                    // the window title; also names the player's settings file
    //     "startupScene": "scenes/main.json",      // loaded when the game starts (relative to this file)
    //     "settingsFile": "collector.json",        // the player's settings file in the user's settings folder (default: made from the title)
    //     "window": { "resizable": true },
    //     "device": { "backend": "auto", "validation": true },
    //     "settings": { "graphics": { "msaa": 4 }, "developer": { "enabled": false } }   // the game's default settings (same format as a settings file)
    //   }
    //
    // Every key is optional. A key that does not exist is an error (so a typo is not silently ignored).
    struct ProjectConfig {
        std::string title{"Lens"};
        std::filesystem::path directory;    // the folder of the project file; empty without one
        std::filesystem::path startupScene; // absolute; empty for none
        std::string settingsFile;           // a file name for the user's settings folder; "" = made from the title
        bool resizable{true};
        std::string backend;                // "", "auto", "vulkan" or "null"
        bool validation{true};
        EngineSettings settings;            // the game's defaults; the player's settings file goes on top of them
    };

    // Reads a project file. Throws std::runtime_error naming the file and the problem.
    [[nodiscard]] ProjectConfig loadProjectConfig(const std::filesystem::path& file);

    // Where the project file is: `requested` if given (it must exist), otherwise lens.json in `programDirectory` (where the program is), otherwise
    // lens.json in the current folder, otherwise `defaultProject` if there is such a file (what lens_add_game builds into a game: its project file in the
    // source folder, so a development build runs from anywhere). Returns nothing if there is none: a game does not need a project file. Throws
    // std::runtime_error if `requested` is not there.
    [[nodiscard]] std::optional<std::filesystem::path> findProjectFile(const std::string& requested, const std::filesystem::path& programDirectory,
                                                                       const std::filesystem::path& defaultProject = {});

} // Lens::Internal
