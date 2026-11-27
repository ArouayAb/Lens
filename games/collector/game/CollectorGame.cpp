#include "CollectorGame.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace Collector {

    namespace {

        struct ScriptedKey {
            long long frame;
            Lens::Key key;
        };
        constexpr ScriptedKey selftestKeys[] = {
            {20, Lens::Key::Num3}, {40, Lens::Key::Num3},                           // vsync through the modes
            {60, Lens::Key::Num5}, {80, Lens::Key::Num5},                           // anisotropy ceiling
            {90, Lens::Key::Num6}, {100, Lens::Key::Num6},                          // overlay size
            {105, Lens::Key::Num7}, {112, Lens::Key::Num7}, {119, Lens::Key::Num7}, // anti-aliasing through the counts
            {123, Lens::Key::Num9}, {130, Lens::Key::Num9},                         // the debug shapes off and on
            {129, Lens::Key::Num1}, {130, Lens::Key::Num1}, {131, Lens::Key::Num2}, {132, Lens::Key::Num2}, {133, Lens::Key::Num8}, {137, Lens::Key::Num0}, {141, Lens::Key::Num0}, {145, Lens::Key::F6}, {148, Lens::Key::F6}, // exposure, two tone mappers, and the sky off and on
            {120, Lens::Key::F3}, {150, Lens::Key::F3},                             // the engine's overlay on and off
            {152, Lens::Key::F8}, {154, Lens::Key::F8}, {156, Lens::Key::F10}, {158, Lens::Key::F10}, // temporal anti-aliasing and motion blur on and off
            {160, Lens::Key::F11}, {162, Lens::Key::F11}, {164, Lens::Key::F12}, {166, Lens::Key::F12}, // reflections and fog off and on
            {168, Lens::Key::F2}, {169, Lens::Key::F2},                             // global illumination off and on
            {172, Lens::Key::F4}, {173, Lens::Key::F4},                             // ambient occlusion off and on
            {170, Lens::Key::Num4}, {220, Lens::Key::Num4}, {270, Lens::Key::Num4}, // borderless, fullscreen, windowed
            {300, Lens::Key::F5}, {310, Lens::Key::Num3}, {320, Lens::Key::F9},     // save, change, load
        };
        constexpr long long selftestLastFrame = 350;

    } // namespace

    size_t CollectorGame::onOption(const char* const* arguments, size_t count)
    {
        const std::string option = arguments[0];
        if (option == "--selftest") {
            selftest_ = true;
            return 1;
        }
        if (option == "--async-load") {
            asyncLoad_ = true;
            return 1;
        }
        if (option == "--seed" || option == "--assets") {
            if (count < 2) return 0; // the engine reports "Unknown option": the value is missing
            if (option == "--seed") {
                try {
                    seed_ = static_cast<uint32_t>(std::stoul(arguments[1]));
                } catch (const std::exception&) {
                    return 0;
                }
            } else {
                assets_ = arguments[1];
                assetsGiven_ = true;
            }
            return 2;
        }
        return 0;
    }

    const char* CollectorGame::usage() const
    {
        return "  --seed N       the level to play (default 1)\n"
               "  --assets DIR   where the game's pictures are (default: the assets folder of the project; \"\" generates a plain floor)\n"
               "  --async-load   reads the pictures and models in the background, with a loading screen, instead of before the first frame\n"
               "  --selftest     presses the settings keys by itself (the window modes briefly fill the screen), then quits\n";
    }

    void CollectorGame::onConfigure(Lens::EngineConfig& config)
    {
        if (!selftest_) return;
        // A self-test must not read or overwrite the player's own settings: it has a file of its own, empty at the start, and the developer tools on
        // (the settings keys need them).
        if (config.settingsFile != nullptr && *config.settingsFile != '\0') {
            selftestSettingsFile_ = (std::filesystem::temp_directory_path() / "lens_collector_selftest_settings.json").string();
            std::filesystem::remove(selftestSettingsFile_);
            config.settingsFile = selftestSettingsFile_.c_str();
        }
        config.settings.developer.enabled = true;
    }

    void CollectorGame::onStart(Lens::Engine& engine, const Lens::GameInfo& info)
    {
        engine_ = &engine;
        roundConfig_.seed = seed_;
        roundConfig_.assetDir = assetsGiven_ ? assets_ : (std::filesystem::path(info.projectDirectory) / "assets").string();
        if (asyncLoad_) {
            preload_ = std::make_unique<Preload>(engine.assets(), Palette::files(roundConfig_.assetDir)); // the round is made when everything is read
            return;
        }
        startRound();
    }

    void CollectorGame::startRound()
    {
        Lens::Engine& engine = *engine_;
        game_ = std::make_unique<Round>(engine, roundConfig_);
        preload_.reset(); // after the palette found its files loaded: the requests give back their references, the palette keeps its own

        std::cout << "Collector: collect all " << game_->rules().coinsToCollect() << " coins and keep away from the red cubes.\n"
                  << "  W A S D or arrows: move   R: new round   Escape: quit\n"
                  << (engine.settings().developer.enabled
                              ? "  Developer tools are on: F3 overlay, 3 vsync, 4 window mode, 5 anisotropy, 6 overlay size, 7 msaa, 1 shadows, 2 hdr, F6 environment, 8 exposure, 0 tone mapping, 9 debug shapes, F4 ambient occlusion, F2 global illumination, F8 temporal aa, F10 motion blur, F11 reflections, F12 fog, F5 save settings, F9 load settings\n"
                              : "  Developer tools are off. Start with --devtools to get the overlay, the controls in the title bar and the settings keys.\n");
    }

    void CollectorGame::playSelfTest()
    {
        for (const ScriptedKey& step : selftestKeys) {
            if (step.frame == selftestFrame_) engine_->inputSink().keyEvent(step.key, true);
            if (step.frame + 1 == selftestFrame_) engine_->inputSink().keyEvent(step.key, false);
        }
        if (selftestFrame_ >= selftestLastFrame) engine_->requestQuit();
        ++selftestFrame_;
    }

    void CollectorGame::drawLoading() const
    {
        Lens::Canvas& canvas = engine_->canvas();
        const Lens::Size size = canvas.size();
        canvas.text({size.width * 0.5f - 90.0f, size.height * 0.5f - 14.0f}, "Loading " + std::to_string(preload_->loaded()) + " of " + std::to_string(preload_->total()), {.size = 28});
    }

    void CollectorGame::onUpdate(double deltaTime)
    {
        if (preload_) { // still reading the files: the frames go on, with a loading screen
            preload_->update();
            if (!preload_->error().empty()) {
                std::cerr << "Collector: could not load its files: " << preload_->error() << '\n';
                engine_->requestQuit();
                return;
            }
            if (!preload_->done()) {
                drawLoading();
                return;
            }
            startRound();
        }
        if (selftest_) playSelfTest();
        game_->update(static_cast<float>(deltaTime));
        if (const std::string notice = game_->takeNotice(); !notice.empty()) std::cout << notice << '\n';
    }

    void CollectorGame::onShutdown()
    {
        if (!game_) return; // asked to quit while it was still loading
        std::cout << game_->status() << '\n';
        if (selftest_) {
            if (Lens::Window* window = engine_->window()) std::cout << "Window title: " << window->title() << '\n';
        }
    }

} // Collector
