#include "engine/CommandLine.hpp"
#include "util/Log.hpp"

#include <stdexcept>

namespace Lens::Internal {

    namespace {

        long long toNumber(const std::string& option, const std::string& value)
        {
            LENS_LOG_BEGIN(debug, "toNumber", option, value);
            size_t used = 0;
            long long number = 0;
            try {
                number = std::stoll(value, &used);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != value.size()) throw std::invalid_argument(option + " needs a whole number, not '" + value + "'");
            LENS_RETURN(debug, "toNumber", number);
        }

        double toSeconds(const std::string& option, const std::string& value)
        {
            LENS_LOG_BEGIN(debug, "toSeconds", option, value);
            size_t used = 0;
            double number = 0.0;
            try {
                number = std::stod(value, &used);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != value.size()) throw std::invalid_argument(option + " needs a number, not '" + value + "'");
            LENS_RETURN(debug, "toSeconds", number);
        }

    } // namespace

    ParsedCommandLine parseCommandLine(const std::vector<std::string>& arguments)
    {
        LENS_LOG_BEGIN(debug, "parseCommandLine", arguments);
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
                if (options.backend != "auto" && options.backend != "vulkan" && options.backend != "null") {
                    throw std::invalid_argument("--backend must be auto, vulkan or null, not '" + options.backend + "'");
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
            else if (name == "--fixed-time") options.fixedTime = toSeconds(name, value());
            else if (name == "--help" || name == "-h") options.help = true;
            else parsed.rest.push_back(arguments[i]);
        }
        LENS_LOG_END(debug, "parseCommandLine", parsed.rest);
        return parsed;
    }

    std::string engineUsage()
    {
        LENS_LOG_BEGIN(debug, "engineUsage");
        LENS_RETURN(debug, "engineUsage", std::string(
            "Options of the engine (every Lens program has them):\n"
            "  --project FILE      the project file (default: lens.json next to the program, or in the current folder)\n"
            "  --headless          no window: the game runs without input, until --frames is reached\n"
            "  --backend NAME      auto, vulkan or null (null draws nothing)\n"
            "  --frames N          stop after N frames\n"
            "  --settings FILE     the engine settings file (default: the game's file in your user settings folder)\n"
            "  --msaa N            anti-aliasing: 1, 2, 4 or 8 samples per pixel (limited to what the GPU supports)\n"
            "  --devtools          turn the developer tools on: the overlay, the list of controls, the settings keys\n"
            "  --screenshot FILE   save the last frame as a PNG when done (needs the Vulkan backend)\n"
            "  --fixed-time S      make the time constant, so every run draws the same picture\n"
            "  --help              this text\n"));
    }

} // Lens::Internal
