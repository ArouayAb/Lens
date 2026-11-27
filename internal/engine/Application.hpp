#pragma once

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace Lens::Internal {

    // Runs a game from its command line and project file, and returns the exit code of the program: 0 for success, 1 if something went wrong while
    // starting or running (the reason is written to `err`), 2 if the command line is wrong (the reason and the usage are written to `err`).
    // `arguments` do not include the program's name; `programPath` is where the program is (the project file is looked for next to it, then in the
    // current folder, then at `defaultProject`).
    //
    // This is the whole life of a game, and the game does not write any of it: the steps are reading the options and the project, making the game
    // object if the program has one (LENS_GAME), building the engine's configuration (the project's settings, the player's settings file, the options on
    // top, whatever the game's onConfigure changes), creating the engine, loading the startup scene, starting the game, looping, shutting the game down
    // and saving the screenshot.
    [[nodiscard]] int runGame(const std::vector<std::string>& arguments, const std::filesystem::path& programPath, std::ostream& out, std::ostream& err,
                              const std::filesystem::path& defaultProject = {});

} // Lens::Internal
