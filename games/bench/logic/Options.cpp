#include "Options.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace Bench {

    namespace {

        std::string lower(std::string_view text)
        {
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

        std::vector<std::string> split(std::string_view text)
        {
            std::vector<std::string> parts;
            size_t start = 0;
            while (start <= text.size()) {
                const size_t end = std::min(text.find(',', start), text.size());
                if (end > start) parts.emplace_back(lower(text.substr(start, end - start)));
                start = end + 1;
            }
            return parts;
        }

    } // namespace

    const Resolution* findResolution(std::string_view text)
    {
        const std::string wanted = lower(text);
        for (const Resolution& resolution : resolutions) {
            if (wanted == resolution.name || wanted == std::to_string(resolution.width) + "x" + std::to_string(resolution.height)) return &resolution;
        }
        if (wanted == "uhd" || wanted == "2160p") return &resolutions[3];
        return nullptr;
    }

    const char* windowName(WindowChoice choice)
    {
        switch (choice) {
            case WindowChoice::Windowed: return "windowed";
            case WindowChoice::Borderless: return "borderless";
            case WindowChoice::Fullscreen: return "fullscreen";
        }
        return "windowed";
    }

    const char* presetName(Preset preset)
    {
        switch (preset) {
            case Preset::Low: return "low";
            case Preset::Medium: return "medium";
            case Preset::High: return "high";
            case Preset::Ultra: return "ultra";
        }
        return "ultra";
    }

    size_t parseOption(Options& options, const char* const* arguments, size_t count, std::string& error)
    {
        error.clear();
        if (count == 0) return 0;
        const std::string_view name = arguments[0];
        if (name == "--quick") {
            options.quick = true;
            return 1;
        }
        if (name == "--check-camera") {
            options.checkCamera = true;
            return 1;
        }
        if (name == "--check-world") {
            options.checkWorld = true;
            return 1;
        }
        if (name == "--stress") {
            options.stress = true;
            return 1;
        }
        const bool ours = name == "--load" || name == "--resolution" || name == "--window" || name == "--preset" || name == "--scene" || name == "--seconds" || name == "--results" || name == "--profile-dir" || name == "--seed" || name == "--assets";
        if (!ours) return 0;
        if (count < 2) {
            error = std::string(name) + " needs a value";
            return 0;
        }
        const std::string_view value = arguments[1];
        if (name == "--resolution") {
            const Resolution* found = findResolution(value);
            if (found == nullptr) {
                error = "--resolution is 720p, 1080p, 1440p or 4k, not '" + std::string(value) + "'";
                return 0;
            }
            options.resolution = *found;
        } else if (name == "--window") {
            const std::string text = lower(value);
            if (text == "windowed") options.window = WindowChoice::Windowed;
            else if (text == "borderless") options.window = WindowChoice::Borderless;
            else if (text == "fullscreen") options.window = WindowChoice::Fullscreen;
            else {
                error = "--window is windowed, borderless or fullscreen, not '" + std::string(value) + "'";
                return 0;
            }
        } else if (name == "--preset") {
            const std::string text = lower(value);
            if (text == "low") options.preset = Preset::Low;
            else if (text == "medium") options.preset = Preset::Medium;
            else if (text == "high") options.preset = Preset::High;
            else if (text == "ultra") options.preset = Preset::Ultra;
            else {
                error = "--preset is low, medium, high or ultra, not '" + std::string(value) + "'";
                return 0;
            }
        } else if (name == "--scene") {
            options.scenes = lower(value) == "all" ? std::vector<std::string>{} : split(value);
            if (options.scenes.empty() && lower(value) != "all") {
                error = "--scene needs scene names separated by commas, or all";
                return 0;
            }
        } else if (name == "--seconds") {
            double seconds = 0.0;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), seconds);
            if (result.ec != std::errc() || result.ptr != value.data() + value.size() || seconds <= 0.0 || seconds > 3600.0) {
                error = "--seconds is a number from 0 to 3600, not '" + std::string(value) + "'";
                return 0;
            }
            options.seconds = seconds;
        } else if (name == "--load") {
            double load = 0.0;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), load);
            if (result.ec != std::errc() || result.ptr != value.data() + value.size() || load < 0.05 || load > 16.0) {
                error = "--load is a number from 0.05 to 16, not '" + std::string(value) + "'";
                return 0;
            }
            options.loadScale = static_cast<float>(load);
        } else if (name == "--seed") {
            unsigned seed = 0;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), seed);
            if (result.ec != std::errc() || result.ptr != value.data() + value.size()) {
                error = "--seed is a whole number, not '" + std::string(value) + "'";
                return 0;
            }
            options.seed = seed;
        } else if (name == "--assets") {
            options.assetDirectory = std::string(value);
        } else if (name == "--results") {
            options.resultsFile = std::string(value);
        } else {
            options.profileDirectory = std::string(value);
        }
        return 2;
    }

    const char* usageText()
    {
        return "  --resolution R    the size of the picture: 720p, 1080p (default), 1440p or 4k (or 1920x1080 and so on)\n"
               "  --window W        windowed (default), borderless or fullscreen\n"
               "  --preset P        low, medium, high or ultra (default, and the reference of the score)\n"
               "  --scene LIST      the scenes to run, separated by commas, or all (default)\n"
               "  --seconds N       how long each scene runs, in seconds (default: its own length)\n"
               "  --quick           a few seconds of every scene, to try things: not a score\n"
               "  --load X          the load of the physics, patrol and storm scenes as a multiple of the reference (default 1; no score unless 1)\n"
               "  --check-world     build each scene and check that no prop floats more than 5 cm above the ground it was placed on, then stop (the exit code says)\n"
               "  --check-camera    build each scene and check that the camera never goes through or too near anything, then stop (the exit code says)\n"
               "  --stress          run those scenes with more and more load until each is twice as slow as the reference, and say what limited it\n"
               "  --results FILE    write the results as JSON\n"
               "  --profile-dir DIR save the profile (frames.csv, trace.json, summary.json) of each scene under DIR\n"
               "  --seed N          the seed of everything made at random (default 1)\n"
               "  --assets DIR      where the downloaded assets are (default: the assets folder of the project; see tools/fetch_bench_assets.py)\n";
    }

} // Bench
