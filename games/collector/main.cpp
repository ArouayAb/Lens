// Collector: a small game built only on the public Lens API (<lens/lens.hpp> and the Lens library).
//
// Collect every coin before the time runs out, and stay away from the red cubes.
//   W A S D / arrow keys  move        R  new round        Escape  quit
//
// Options (mostly for tests and screenshots):
//   --seed N            the level to play (default 1)
//   --assets DIR        where floor.jpg is (default: the game's own assets folder; "" generates a plain floor)
//   --headless          no window: the game runs without input, until --frames is reached
//   --frames N          stop after N frames
//   --backend null      do not draw
//   --screenshot FILE   with --headless: save the last frame as a PNG (needs the Vulkan backend)
#include <cstdlib>
#include <iostream>
#include <lens/lens.hpp>
#include <stdexcept>
#include <string>
#include "game/Game.hpp"

namespace {

    struct Options {
        uint32_t seed{1};
        std::string assets{COLLECTOR_ASSET_DIR};
        bool headless{false};
        long long frames{-1}; // -1: until the window is closed
        Lens::Backend backend{Lens::Backend::Auto};
        std::string screenshot;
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
            else if (name == "--frames") options.frames = std::stoll(value());
            else if (name == "--headless") options.headless = true;
            else if (name == "--backend") options.backend = value() == "null" ? Lens::Backend::Null : Lens::Backend::Vulkan;
            else if (name == "--screenshot") options.screenshot = value();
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

        // The engine must outlive the game: the game's destructor removes its entities from the engine's scene.
        auto engine = Lens::Engine::create(engineConfig);

        Collector::GameConfig gameConfig;
        gameConfig.seed = options.seed;
        gameConfig.assetDir = options.assets;
        Collector::Game game(*engine, gameConfig);

        std::cout << "Collector: collect all " << game.rules().coinsToCollect() << " coins. "
                  << "W A S D or arrows to move, R for a new round, Escape to quit.\n";

        long long frame = 0;
        engine->run([&](Lens::Engine& running, double deltaTime) {
            game.update(static_cast<float>(deltaTime));
            if (options.frames >= 0 && ++frame >= options.frames) {
                running.requestQuit();
            }
        });

        std::cout << game.status() << '\n';
        if (!options.screenshot.empty() && !engine->renderToFile({1280, 720}, options.screenshot.c_str())) {
            throw Lens::Error(Lens::lastError());
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
