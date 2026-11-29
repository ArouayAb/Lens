#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Bench {

    // How big the picture is: the choices of --resolution.
    struct Resolution {
        const char* name;
        int width;
        int height;
        [[nodiscard]] long long pixels() const { return static_cast<long long>(width) * height; }
    };
    inline constexpr Resolution resolutions[] = {{"720p", 1280, 720}, {"1080p", 1920, 1080}, {"1440p", 2560, 1440}, {"4k", 3840, 2160}};

    enum class WindowChoice { Windowed, Borderless, Fullscreen };

    // How much the benchmark asks of the machine. Ultra is the reference: everything the engine has, at its best.
    enum class Preset { Low, Medium, High, Ultra };

    // What the command line chose. Every run is by these: two runs only compare when they agree on the resolution and the preset.
    struct Options {
        Resolution resolution{resolutions[1]};   // 1080p
        WindowChoice window{WindowChoice::Windowed};
        Preset preset{Preset::Ultra};
        std::vector<std::string> scenes;          // the scenes to run, in order; empty is all of them
        double seconds{0.0};                      // how long each scene runs, in seconds of its own time; 0 is the scene's own length
        bool quick{false};                        // a short run of every scene (a few seconds), for trying things out: its numbers are not a score
        std::string resultsFile;                  // where the results are written as JSON ("" for none)
        std::string profileDirectory;             // where the profile of each scene is saved ("" for none)
        std::string assetDirectory;               // where the downloaded models, textures, skies and sounds are ("" is the assets folder of the project)
        bool checkWorld{false};                   // build each scene and check that no prop floats above the ground it was placed on, then stop (no run, no score)
        bool checkCamera{false};                  // build each scene and check that its camera path does not go through anything, then stop (no run, no score)
        bool stress{false};                       // the stress ramp: the scalable scenes again and again with more load, until each breaks
        float loadScale{1.0f};                    // a share of the load of the reference (the counts of bodies, walkers and particles)
        unsigned seed{1};                         // for the things that are made at random: the same seed, the same world
    };

    // Reads the option at `arguments[0]` (and its value). Returns how many arguments it took, or 0 if it is not an option of the benchmark; then `error` says what is wrong when it is one with a bad
    // value (and the return is 0 too: the caller reports `error` if it is not empty).
    [[nodiscard]] size_t parseOption(Options& options, const char* const* arguments, size_t count, std::string& error);

    // The names that go with the choices, as typed on the command line.
    [[nodiscard]] const char* windowName(WindowChoice choice);
    [[nodiscard]] const char* presetName(Preset preset);

    // "720p" and so on, in any case, or "1280x720": the resolution, or null if it is not one.
    [[nodiscard]] const Resolution* findResolution(std::string_view text);

    // The options of the benchmark, one per line, for --help.
    [[nodiscard]] const char* usageText();

} // Bench
