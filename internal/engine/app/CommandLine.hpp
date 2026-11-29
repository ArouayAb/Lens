#pragma once

#include <optional>
#include <string>
#include <vector>

namespace Lens::Internal {

    // What the command line asks of the engine itself. Every program that is run by Lens (see Application) understands these, so a game does not
    // write the code for them.
    struct EngineOptions {
        std::string project;         // --project FILE: the project file (default: lens.json next to the program, or in the current folder)
        bool headless{false};        // --headless: no window; the game runs without input
        std::string backend;         // --backend auto|vulkan|null ("" = what the project says)
        long long frames{-1};        // --frames N: stop after N frames (-1 = until the window is closed)
        std::string settingsFile;    // --settings FILE: the engine settings file (default: the game's file in the user's settings folder)
        int msaa{0};                 // --msaa N: anti-aliasing samples per pixel (0 = what the settings say)
        bool devtools{false};        // --devtools: turn the developer tools on
        std::string screenshot;      // --screenshot FILE: save the last frame as a PNG when done (needs the Vulkan backend)
        std::string profileOut;      // --profile-out DIR: record every frame with the profiler and save frames.csv, trace.json and summary.json into DIR when done
        long long profileFrames{0};  // --profile-frames N: with --profile-out, stop after N recorded frames (0 = until the program ends some other way)
        long long profileWarmup{0};  // --profile-warmup N: with --profile-out, the first N frames are not recorded
        std::optional<double> fixedTime; // --fixed-time SECONDS: make time() constant (the same picture every run)
        std::string inspect;         // --inspect PATH: listen for the inspection tool on this Unix socket (builds with LENS_INSPECT only)
        std::string inspectScenes;   // --inspect-scenes DIR: the folder of scene files of scene.load and scene.save (default: "scenes")
        std::string inspectGoldens;  // --inspect-goldens DIR: the folder of golden pictures of the inspection tool (default: "goldens")
        bool inspectWait{false};     // --inspect-wait: hold the engine at frame 0 until the tool lets it run (needs --inspect)
        bool help{false};            // --help
    };

    struct ParsedCommandLine {
        EngineOptions options;
        // Everything the engine did not recognise, in the order it was written: for the game (its own options, or file names).
        std::vector<std::string> rest;
    };

    // Reads the options above from `arguments` (without the program's name). `--name value` and `--name=value` both work. Throws
    // std::invalid_argument, naming the option, when a value is missing or is not what the option needs.
    [[nodiscard]] ParsedCommandLine parseCommandLine(const std::vector<std::string>& arguments);

    // The text printed for --help: the engine's options.
    [[nodiscard]] std::string engineUsage();

} // Lens::Internal
