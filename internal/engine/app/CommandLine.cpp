#include "engine/app/CommandLine.hpp"

#include <lens/profiling/Profiler.hpp>
#include <stdexcept>
#include "engine/common/EnumNames.hpp"

namespace Lens::Internal {

    namespace {

        long long toNumber(const std::string& option, const std::string& value)
        {
            size_t used = 0;
            long long number = 0;
            try {
                number = std::stoll(value, &used);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != value.size()) throw std::invalid_argument(option + " needs a whole number, not '" + value + "'");
            return number;
        }

        double toSeconds(const std::string& option, const std::string& value)
        {
            size_t used = 0;
            double number = 0.0;
            try {
                number = std::stod(value, &used);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != value.size()) throw std::invalid_argument(option + " needs a number, not '" + value + "'");
            return number;
        }

    } // namespace

    ParsedCommandLine parseCommandLine(const std::vector<std::string>& arguments)
    {
        ParsedCommandLine parsed;
        EngineOptions& options = parsed.options;

        for (size_t i = 0; i < arguments.size(); ++i) {
            std::string name = arguments[i];
            std::string inlineValue;
            bool hasInlineValue = false;
            if (name.rfind("--", 0) == 0) {
                if (const size_t equals = name.find('='); equals != std::string::npos) {
                    inlineValue = name.substr(equals + 1);
                    name = name.substr(0, equals);
                    hasInlineValue = true;
                }
            }
            // The value of an option: after '=', or the next argument.
            const auto value = [&]() -> std::string {
                if (hasInlineValue) return inlineValue;
                if (i + 1 >= arguments.size()) throw std::invalid_argument(name + " needs a value");
                return arguments[++i];
            };

            if (name == "--project") options.project = value();
            else if (name == "--headless") options.headless = true;
            else if (name == "--backend") {
                options.backend = value();
                if (!valueOf<Backend>(options.backend)) {
                    throw std::invalid_argument("--backend must be " + choicesOf<Backend>() + ", not '" + options.backend + "'");
                }
            }
            else if (name == "--frames") {
                options.frames = toNumber(name, value());
                if (options.frames < 0) throw std::invalid_argument("--frames needs a number that is not negative");
            }
            else if (name == "--settings") options.settingsFile = value();
            else if (name == "--msaa") {
                const long long samples = toNumber(name, value());
                if (samples != 1 && samples != 2 && samples != 4 && samples != 8) throw std::invalid_argument("--msaa must be 1, 2, 4 or 8");
                options.msaa = static_cast<int>(samples);
            }
            else if (name == "--devtools") options.devtools = true;
            else if (name == "--screenshot") options.screenshot = value();
            else if (name == "--profile-out") options.profileOut = value();
            else if (name == "--profile-frames") {
                options.profileFrames = toNumber(name, value());
                if (options.profileFrames < 0 || options.profileFrames > static_cast<long long>(Profiler::maxRecordedFrames)) {
                    throw std::invalid_argument("--profile-frames needs a number from 0 to " + std::to_string(Profiler::maxRecordedFrames));
                }
            }
            else if (name == "--profile-warmup") {
                options.profileWarmup = toNumber(name, value());
                if (options.profileWarmup < 0) throw std::invalid_argument("--profile-warmup needs a number that is not negative");
            }
            else if (name == "--fixed-time") options.fixedTime = toSeconds(name, value());
            else if (name == "--inspect") options.inspect = value();
            else if (name == "--inspect-wait") options.inspectWait = true;
            else if (name == "--inspect-goldens") options.inspectGoldens = value();
            else if (name == "--inspect-scenes") options.inspectScenes = value();
            else if (name == "--help" || name == "-h") options.help = true;
            else parsed.rest.push_back(arguments[i]);
        }
        if (options.inspectWait && options.inspect.empty()) throw std::invalid_argument("--inspect-wait needs --inspect PATH: the engine waits for a tool to connect there");
        if (options.profileOut.empty() && (options.profileFrames > 0 || options.profileWarmup > 0)) {
            throw std::invalid_argument("--profile-frames and --profile-warmup need --profile-out");
        }
        return parsed;
    }

    std::string engineUsage()
    {
        return std::string(
            "Options of the engine (every Lens program has them):\n"
            "  --project FILE      the project file (default: lens.json next to the program, or in the current folder)\n"
            "  --headless          no window: the game runs without input, until --frames is reached\n"
            "  --backend NAME      auto, vulkan or null (null draws nothing)\n"
            "  --frames N          stop after N frames\n"
            "  --settings FILE     the engine settings file (default: the game's file in your user settings folder)\n"
            "  --msaa N            anti-aliasing: 1, 2, 4 or 8 samples per pixel (limited to what the GPU supports)\n"
            "  --devtools          turn the developer tools on: the overlay, the list of controls, the settings keys\n"
            "  --screenshot FILE   save the last frame as a PNG when done (needs the Vulkan backend)\n"
            "  --profile-out DIR   record every frame with the profiler and save frames.csv, trace.json (open it in ui.perfetto.dev) and summary.json into DIR\n"
            "  --profile-frames N  with --profile-out: stop after N recorded frames\n"
            "  --profile-warmup N  with --profile-out: do not record the first N frames\n"
            "  --fixed-time S      make the time constant, so every run draws the same picture\n"
            "  --inspect PATH      listen on this Unix socket for the inspection tool (not in release builds)\n"
            "  --inspect-wait      with --inspect: hold the engine at frame 0 until the tool lets it run\n"
            "  --inspect-goldens DIR  with --inspect: the folder of golden pictures (default: goldens)\n"
            "  --inspect-scenes DIR   with --inspect: the folder of scene files for scene.load and scene.save (default: scenes)\n"
            "  --help              this text\n");
    }

} // Lens::Internal
