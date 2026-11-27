#pragma once

#include <cstdint>
#include <lens/lens.hpp>
#include <memory>
#include <string>
#include "Preload.hpp"
#include "Round.hpp"

namespace Collector {

    // Collector as the engine sees it: the Lens::Game of this program. The engine makes it, gives it the command line options the engine does not know,
    // and calls its hooks; there is no `main` (see entry.cpp and lens.json). It builds the Collector::Round (rules, world, keys) when the engine is ready
    // and moves it along every frame. What belongs to the program and not to the game (the window, the settings file, --frames, --screenshot) is the
    // engine's.
    //
    //   --seed N       the level to play (default 1)
    //   --assets DIR   where the game's pictures are (default: the assets folder next to lens.json; "" generates a plain floor)
    //   --async-load   reads the pictures and models in the background, with a loading screen, instead of before the first frame
    //   --selftest     presses the settings keys by itself (the window modes briefly fill the screen), then quits
    class CollectorGame final : public Lens::Game {
    public:
        size_t onOption(const char* const* arguments, size_t count) override;
        [[nodiscard]] const char* usage() const override;
        void onConfigure(Lens::EngineConfig& config) override;
        void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override;
        void onUpdate(double deltaTime) override;
        void onShutdown() override;

    private:
        // The round is made: the palette, the world, the keys. With --async-load that is when everything has been read.
        void startRound();
        // The loading screen: what is loaded of what, drawn on the canvas.
        void drawLoading() const;

        // The self test feeds key presses to the engine's input at fixed frames, exactly as the window would.
        void playSelfTest();

        uint32_t seed_{1};
        std::string assets_;
        bool assetsGiven_{false};
        bool selftest_{false};
        bool asyncLoad_{false};
        std::unique_ptr<Preload> preload_; // while the files are being read (--async-load)
        RoundConfig roundConfig_;
        std::string selftestSettingsFile_; // kept here: the engine configuration only points to it

        Lens::Engine* engine_{nullptr};
        std::unique_ptr<Round> game_;
        long long selftestFrame_{0};
    };

} // Collector
