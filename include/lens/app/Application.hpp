#pragma once

#include <lens/Api.hpp>

namespace Lens {

    // Runs a whole game, as the engine's job: you write the entities, the engine writes `main`.
    //
    // It reads the command line and the project file (lens.json), creates the engine with the game's settings and the player's settings file,
    // loads the startup scene, runs the frame loop until the window is closed (or --frames is reached), saves a screenshot if asked, and returns what the
    // program should return. Every Lens program understands the same options (--headless, --frames, --backend, --settings, --msaa, --devtools,
    // --screenshot, --profile-out, --fixed-time, --project, --help); run any of them with --help.
    //
    // A game normally does not call this: it links `Lens::main`, whose main() does:
    //
    //     int main(int argc, char** argv) { return Lens::runApplication(argc, argv); }
    //
    // The project file is the one named by --project, or lens.json next to the program or in the current folder, or `defaultProject` (what
    // lens_add_game passes: the project file in the game's source folder, for development). A game with no project file at all still runs.
    //
    // If the program has a Game (LENS_GAME), the engine makes it and calls its hooks (see Game); options the engine does not know are offered to it.
    LENS_API int runApplication(int argc, char** argv, const char* defaultProject = nullptr);

} // Lens
