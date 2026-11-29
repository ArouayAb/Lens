#include "engine/app/Application.hpp"
#include "util/diagnostics/Log.hpp"

#include <algorithm>
#include <exception>
#include <limits>
#include <iostream>
#include <lens/app/Application.hpp>
#include <lens/app/Engine.hpp>
#include "engine/app/CommandLine.hpp"
#include "engine/common/EnumNames.hpp"
#include "engine/app/GameRegistry.hpp"
#include "engine/app/ProjectConfig.hpp"
#include "platform/files/UserDirectories.hpp"

namespace Lens::Internal {

    namespace {

        // The size of the picture --screenshot saves.
        constexpr SizeI screenshotSize{1280, 720};

        // Where the player's settings are: the file named on the command line, otherwise the game's file in the user's settings folder. A game that runs
        // without a window (tests, screenshots) neither reads nor writes the player's settings unless a file is named.
        std::string settingsFileFor(const EngineOptions& options, const ProjectConfig& project)
        {
            if (!options.settingsFile.empty()) return options.settingsFile;
            if (options.headless) return std::string{};
            const std::string name = !project.settingsFile.empty() ? project.settingsFile : settingsFileNameFor(project.title);
            return (userSettingsDirectory() / name).string();
        }

    } // namespace

    int runGame(const std::vector<std::string>& arguments, const std::filesystem::path& programPath, std::ostream& out, std::ostream& err,
                const std::filesystem::path& defaultProject)
    {
        ParsedCommandLine command;
        try {
            command = parseCommandLine(arguments);
        } catch (const std::invalid_argument& error) {
            err << error.what() << "\n\n" << engineUsage();
            return 2;
        }
        const EngineOptions& options = command.options;

        // The game of this program, if it has one: it takes the options the engine did not know, and says what they are for --help.
        GamePtr game = createRegisteredGame();
        const std::string usage = engineUsage() + (game != nullptr && *game->usage() != '\0' ? std::string("\nOptions of the game:\n") + game->usage() : std::string());
        if (options.help) {
            out << usage;
            return 0;
        }
        {
            std::vector<const char*> words;
            for (const std::string& word : command.rest) words.push_back(word.c_str());
            for (size_t i = 0; i < words.size();) {
                const size_t used = game != nullptr ? game->onOption(words.data() + i, words.size() - i) : 0;
                if (used == 0 || used > words.size() - i) {
                    err << "Unknown option " << words[i] << "\n\n" << usage;
                    return 2;
                }
                i += used;
            }
        }

        try {
            // What the game says about itself, if it has a project file.
            ProjectConfig project;
            if (const auto file = findProjectFile(options.project, programPath.parent_path(), defaultProject)) project = loadProjectConfig(*file);

            // The engine's configuration: the project's settings, the player's settings file (the engine reads it), and the options on top.
            const std::string settingsFile = settingsFileFor(options, project);
            EngineConfig config;
            config.headless = options.headless;
            config.window.title = project.title.c_str();
            config.window.resizable = project.resizable;
            config.device.backend = valueOf<Backend>(options.backend).value_or(valueOf<Backend>(project.backend).value_or(Backend::Auto));
            config.device.validation = project.validation;
            if (options.fixedTime) {
                config.clock.fixed = true;
                config.clock.fixedTime = *options.fixedTime;
            }
            if (!options.inspect.empty()) {
                config.inspect.socket = options.inspect.c_str();
                config.inspect.waitAtStart = options.inspectWait;
                if (!options.inspectGoldens.empty()) config.inspect.goldenDirectory = options.inspectGoldens.c_str();
                if (!options.inspectScenes.empty()) config.inspect.sceneDirectory = options.inspectScenes.c_str();
            }
            config.settings = project.settings;
            config.settingsFile = settingsFile.c_str();
            if (game != nullptr) game->onConfigure(config); // the game may change anything, the settings file included
            const std::string usedSettingsFile = config.settingsFile != nullptr ? config.settingsFile : "";
            if (!usedSettingsFile.empty() && std::filesystem::exists(usedSettingsFile)) out << "Loaded settings from " << usedSettingsFile << '\n';

            Ptr<Engine> engine = Engine::create(config);
            // The game goes first when this scope ends, however it ends (members are destroyed in the opposite order of their declaration, and this guard is
            // declared after the engine): the game's destructor may remove its entities from the engine's scene.
            struct ReleaseGameFirst {
                GamePtr& game;
                ~ReleaseGameFirst() { game.reset(); }
            } releaseGameFirst{game};

            // The options of the command line win over the player's settings file, which the engine has just read on top of the project's settings: so they are
            // applied now, and not put into the configuration above.
            const bool profiling = !options.profileOut.empty();
            if (options.devtools || options.msaa > 0 || profiling) {
                EngineSettings settings = engine->settings();
                if (options.devtools) settings.developer.enabled = true;
                if (options.msaa > 0) settings.graphics.msaa = options.msaa;
                if (profiling) settings.developer.profiler = true;
                static_cast<void>(engine->applySettings(settings));
            }

            if (!project.startupScene.empty() && engine->scene().loadFile(project.startupScene.string().c_str()) < 0) throw Error(lastError());

            const std::string directory = project.directory.string();
            if (game != nullptr) game->onStart(*engine, GameInfo{project.title.c_str(), directory.c_str()});

            if (profiling) engine->profiler().startRecording(static_cast<uint32_t>(std::min<long long>(options.profileWarmup, std::numeric_limits<uint32_t>::max())));

            long long frame = 0;
            engine->run([&](Engine& running, double deltaTime) {
                if (game != nullptr) game->onUpdate(deltaTime);
                if (options.frames >= 0 && ++frame >= options.frames) running.requestQuit();
                // This frame is recorded when it ends, so it is the last one wanted when all the others are in.
                if (profiling && options.profileFrames > 0 && running.profiler().recordedFrames() + 1 >= options.profileFrames) running.requestQuit();
            });
            if (game != nullptr) game->onShutdown();
            if (profiling) {
                engine->profiler().stopRecording();
                if (!engine->profiler().save(options.profileOut.c_str())) throw Error(lastError());
                out << "Profile of " << engine->profiler().recordedFrames() << " frames saved to " << options.profileOut << '\n';
            }
            LENS_LOG(info, "The game stopped after {} frames", engine->frameCount());

            if (!options.screenshot.empty() && !engine->renderToFile(screenshotSize, options.screenshot.c_str())) throw Error(lastError());
        } catch (const std::exception& error) {
            err << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // Lens::Internal

namespace Lens {

    int runApplication(int argc, char** argv, const char* defaultProject)
    {
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i) arguments.emplace_back(argv[i]);
        const std::filesystem::path program = argc > 0 && argv[0] != nullptr ? std::filesystem::absolute(argv[0]) : std::filesystem::path();
        return Internal::runGame(arguments, program, std::cout, std::cerr, defaultProject != nullptr ? std::filesystem::path(defaultProject) : std::filesystem::path());
    }

} // Lens
