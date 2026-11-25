#include "engine/Application.hpp"
#include "util/Log.hpp"

#include <exception>
#include <iostream>
#include <lens/Application.hpp>
#include <lens/Engine.hpp>
#include "engine/CommandLine.hpp"
#include "engine/GameRegistry.hpp"
#include "engine/ProjectConfig.hpp"
#include "platform/UserDirectories.hpp"

namespace Lens::Internal {

    namespace {

        Backend backendFrom(const std::string& name, Backend fallback)
        {
            LENS_LOG_BEGIN(debug, "backendFrom", name);
            if (name == "vulkan") LENS_RETURN(debug, "backendFrom", Backend::Vulkan);
            if (name == "null") LENS_RETURN(debug, "backendFrom", Backend::Null);
            if (name == "auto") LENS_RETURN(debug, "backendFrom", Backend::Auto);
            LENS_RETURN(debug, "backendFrom", fallback);
        }

        // Where the player's settings are: the file named on the command line, otherwise the game's file in the user's settings folder. A game that runs
        // without a window (tests, screenshots) neither reads nor writes the player's settings unless a file is named.
        std::string settingsFileFor(const EngineOptions& options, const ProjectConfig& project)
        {
            LENS_LOG_BEGIN(debug, "settingsFileFor", options, project);
            if (!options.settingsFile.empty()) LENS_RETURN(debug, "settingsFileFor", options.settingsFile);
            if (options.headless) LENS_RETURN(debug, "settingsFileFor", std::string{});
            const std::string name = !project.settingsFile.empty() ? project.settingsFile : settingsFileNameFor(project.title);
            LENS_RETURN(debug, "settingsFileFor", (userSettingsDirectory() / name).string());
        }

    } // namespace

    int runGame(const std::vector<std::string>& arguments, const std::filesystem::path& programPath, std::ostream& out, std::ostream& err,
                const std::filesystem::path& defaultProject)
    {
        LENS_LOG_BEGIN(info, "runGame", arguments, programPath, defaultProject);
        ParsedCommandLine command;
        try {
            command = parseCommandLine(arguments);
        } catch (const std::invalid_argument& error) {
            err << error.what() << "\n\n" << engineUsage();
            LENS_RETURN(info, "runGame", 2);
        }
        const EngineOptions& options = command.options;

        // The game of this program, if it has one: it takes the options the engine did not know, and says what they are for --help.
        GamePtr game = createRegisteredGame();
        const std::string usage = engineUsage() + (game != nullptr && *game->usage() != '\0' ? std::string("\nOptions of the game:\n") + game->usage() : std::string());
        if (options.help) {
            out << usage;
            LENS_RETURN(info, "runGame", 0);
        }
        {
            std::vector<const char*> words;
            for (const std::string& word : command.rest) words.push_back(word.c_str());
            for (size_t i = 0; i < words.size();) {
                const size_t used = game != nullptr ? game->onOption(words.data() + i, words.size() - i) : 0;
                if (used == 0 || used > words.size() - i) {
                    err << "Unknown option " << words[i] << "\n\n" << usage;
                    LENS_RETURN(info, "runGame", 2);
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
            config.device.backend = backendFrom(options.backend, backendFrom(project.backend, Backend::Auto));
            config.device.validation = project.validation;
            if (options.fixedTime) {
                config.clock.fixed = true;
                config.clock.fixedTime = *options.fixedTime;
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
                ~ReleaseGameFirst() {
                    LENS_LOG_BEGIN(debug, "runGame::ReleaseGameFirst::~ReleaseGameFirst"); game.reset();  LENS_LOG_END(debug, "runGame::ReleaseGameFirst::~ReleaseGameFirst"); }
            } releaseGameFirst{game};

            if (options.devtools || options.msaa > 0) {
                EngineSettings settings = engine->settings();
                if (options.devtools) settings.developer.enabled = true;
                if (options.msaa > 0) settings.graphics.msaa = options.msaa;
                static_cast<void>(engine->applySettings(settings));
            }

            if (!project.startupScene.empty() && engine->scene().loadFile(project.startupScene.string().c_str()) < 0) throw Error(lastError());

            const std::string directory = project.directory.string();
            if (game != nullptr) game->onStart(*engine, GameInfo{project.title.c_str(), directory.c_str()});

            long long frame = 0;
            engine->run([&](Engine& running, double deltaTime) {
                if (game != nullptr) game->onUpdate(deltaTime);
                if (options.frames >= 0 && ++frame >= options.frames) running.requestQuit();
            });
            if (game != nullptr) game->onShutdown();

            if (!options.screenshot.empty() && !engine->renderToFile({1280, 720}, options.screenshot.c_str())) throw Error(lastError());
        } catch (const std::exception& error) {
            err << error.what() << '\n';
            LENS_RETURN(info, "runGame", 1);
        }
        LENS_RETURN(info, "runGame", 0);
    }

} // Lens::Internal

namespace Lens {

    int runApplication(int argc, char** argv, const char* defaultProject)
    {
        LENS_LOG_BEGIN(info, "runApplication", argc, defaultProject);
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i) arguments.emplace_back(argv[i]);
        const std::filesystem::path program = argc > 0 && argv[0] != nullptr ? std::filesystem::absolute(argv[0]) : std::filesystem::path();
        LENS_RETURN(info, "runApplication", Internal::runGame(arguments, program, std::cout, std::cerr, defaultProject != nullptr ? std::filesystem::path(defaultProject) : std::filesystem::path()));
    }

} // Lens
