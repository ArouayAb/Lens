// Collector: a small game built only on the public Lens API (<lens/lens.hpp> and the Lens library).
//
// Collect every coin before the time runs out, and stay away from the red cubes.
//   W A S D / arrow keys  move        R  new round        Escape  quit
//   3 vsync   4 window mode   5 anisotropy ceiling   6 overlay size   F5 save settings   F9 load settings   F3 developer overlay
//
// Options (mostly for tests and screenshots):
//   --seed N            the level to play (default 1)
//   --msaa N            anti-aliasing: 1, 2, 4 or 8 samples per pixel (limited to what the GPU supports; default: the saved setting)
//   --devtools          turn the developer tools on: the overlay, the list of controls in the title bar, and the settings keys
//                       (the same as "developer": {"enabled": true} in the settings file)
//   --settings FILE     the engine settings file (default: Collector's file in your user settings folder)
//   --assets DIR        where floor.jpg is (default: the game's own assets folder; "" generates a plain floor)
//   --headless          no window: the game runs without input, until --frames is reached
//   --frames N          stop after N frames
//   --backend null      do not draw
//   --screenshot FILE   with --headless: save the last frame as a PNG (needs the Vulkan backend)
//   --selftest          presses the settings keys by itself (the window modes briefly fill the screen), then exits
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <lens/lens.hpp>
#include <stdexcept>
#include <string>
#include "game/Game.hpp"

namespace {

    struct Options {
        uint32_t seed{1};
        std::string assets{COLLECTOR_ASSET_DIR};
        std::string settings; // empty: the file in the user's settings folder
        bool headless{false};
        long long frames{-1}; // -1: until the window is closed
        Lens::Backend backend{Lens::Backend::Auto};
        std::string screenshot;
        bool selftest{false};
        bool devtools{false};
        int msaa{0}; // 0: from the settings
    };

    Options parseOptions(int argc, char** argv)
    {
        Options options;
        for (int i = 1; i < argc; ++i) {
            const std::string name = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument(name + " needs a value");
                return argv[++i];
            };
            if (name == "--seed") options.seed = static_cast<uint32_t>(std::stoul(value()));
            else if (name == "--assets") options.assets = value();
            else if (name == "--settings") options.settings = value();
            else if (name == "--frames") options.frames = std::stoll(value());
            else if (name == "--headless") options.headless = true;
            else if (name == "--backend") options.backend = value() == "null" ? Lens::Backend::Null : Lens::Backend::Vulkan;
            else if (name == "--screenshot") options.screenshot = value();
            else if (name == "--selftest") options.selftest = true;
            else if (name == "--devtools") options.devtools = true;
            else if (name == "--msaa") options.msaa = std::stoi(value());
            else throw std::invalid_argument("Unknown option " + name);
        }
        return options;
    }

} // namespace

int main(int argc, char** argv)
{
    try {
        const Options options = parseOptions(argc, argv);

        Lens::EngineConfig engineConfig;
        engineConfig.title = "Collector";
        engineConfig.headless = options.headless;
        engineConfig.backend = options.backend;

        // The player's saved settings, if there are any, are what the engine starts with. A game that is run without a window
        // (tests, screenshots) neither reads nor writes them.
        // A self-test must not read or overwrite the player's own settings: it has a file of its own, empty at the start.
        std::string settingsFile;
        if (!options.headless) {
            if (!options.settings.empty()) settingsFile = options.settings;
            else if (options.selftest) settingsFile = (std::filesystem::temp_directory_path() / "lens_collector_selftest_settings.json").string();
            else settingsFile = Collector::userSettingsFile("collector_settings.json");
            if (options.selftest && options.settings.empty()) std::filesystem::remove(settingsFile);
        }
        if (!settingsFile.empty() && Lens::loadSettings(settingsFile.c_str(), &engineConfig.settings)) {
            std::cout << "Loaded settings from " << settingsFile << '\n';
        }

        if (options.devtools || options.selftest) engineConfig.settings.developer.enabled = true;
        if (options.msaa > 0) engineConfig.settings.graphics.msaa = options.msaa;

        // The engine must outlive the game: the game's destructor removes its entities from the engine's scene.
        auto engine = Lens::Engine::create(engineConfig);

        Collector::GameConfig gameConfig;
        gameConfig.seed = options.seed;
        gameConfig.assetDir = options.assets;
        gameConfig.settingsFile = settingsFile;
        Collector::Game game(*engine, gameConfig);

        std::cout << "Collector: collect all " << game.rules().coinsToCollect() << " coins and keep away from the red cubes.\n"
                  << "  W A S D or arrows: move   R: new round   Escape: quit\n"
                  << (engine->settings().developer.enabled
                              ? "  Developer tools are on: F3 overlay, 3 vsync, 4 window mode, 5 anisotropy, 6 overlay size, 7 msaa, 9 debug shapes, F5 save settings, F9 load settings\n"
                              : "  Developer tools are off. Start with --devtools to get the overlay, the controls in the title bar and the settings keys.\n");

        // The self test feeds key presses to the engine's input at fixed frames, exactly as the window would.
        struct ScriptedKey {
            long long frame;
            Lens::Key key;
        };
        const ScriptedKey script[] = {
            {20, Lens::Key::Num3}, {40, Lens::Key::Num3},                           // vsync through the modes
            {60, Lens::Key::Num5}, {80, Lens::Key::Num5},                           // anisotropy ceiling
            {90, Lens::Key::Num6}, {100, Lens::Key::Num6},                          // overlay size
            {105, Lens::Key::Num7}, {112, Lens::Key::Num7}, {119, Lens::Key::Num7}, // anti-aliasing through the counts
            {123, Lens::Key::Num9}, {130, Lens::Key::Num9},                         // the debug shapes off and on
            {120, Lens::Key::F3}, {150, Lens::Key::F3},                             // the engine's overlay on and off
            {170, Lens::Key::Num4}, {220, Lens::Key::Num4}, {270, Lens::Key::Num4}, // borderless, fullscreen, windowed
            {300, Lens::Key::F5}, {310, Lens::Key::Num3}, {320, Lens::Key::F9},     // save, change, load
        };

        long long frame = 0;
        long long scriptFrame = 0;
        engine->run([&](Lens::Engine& running, double deltaTime) {
            if (options.selftest) {
                for (const ScriptedKey& step : script) {
                    if (step.frame == scriptFrame) running.inputSink().keyEvent(step.key, true);
                    if (step.frame + 1 == scriptFrame) running.inputSink().keyEvent(step.key, false);
                }
                if (scriptFrame >= 350) running.requestQuit();
                ++scriptFrame;
            }
            game.update(static_cast<float>(deltaTime));
            if (const std::string notice = game.takeNotice(); !notice.empty()) std::cout << notice << '\n';
            if (options.frames >= 0 && ++frame >= options.frames) {
                running.requestQuit();
            }
        });

        std::cout << game.status() << '\n';
        if (options.selftest) {
            if (Lens::Window* window = engine->window()) std::cout << "Window title: " << window->title() << '\n';
        }
        if (!options.screenshot.empty() && !engine->renderToFile({1280, 720}, options.screenshot.c_str())) {
            throw Lens::Error(Lens::lastError());
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
