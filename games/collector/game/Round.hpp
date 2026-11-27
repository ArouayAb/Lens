#pragma once

#include <cstdint>
#include <lens/lens.hpp>
#include <string>
#include <utility>
#include "Level.hpp"
#include "Palette.hpp"
#include "Rules.hpp"
#include "Controls.hpp"
#include "SettingsKeys.hpp"
#include "Sounds.hpp"
#include "World.hpp"

namespace Collector {

    struct RoundConfig {
        uint32_t seed{1};
        std::string assetDir; // where floor.jpg is; empty = generate a plain floor instead
        LevelConfig level;
        RulesConfig rules;
    };

    // Ties the three parts together every frame:
    //   Rules  decides what the events mean (score, lives, time, win or lose),
    //   World  holds the entities,
    //   Round   watches the world for events (a pickup, a hit) and tells the rules, then shows the result.
    // It also reads the keys that are about the game itself: R restarts, Escape quits, and the settings keys (see SettingsKeys).
    class Round {
    public:
        Round(Lens::Engine& engine, const RoundConfig& config);

        // Call once per frame, after the entities have moved things (Engine::run does that for its callback).
        void update(float deltaTime);

        // Starts a new round with the next level (the seed goes up by one).
        void restart();

        [[nodiscard]] const Rules& rules() const { return rules_; }
        [[nodiscard]] const World& world() const { return world_; }
        [[nodiscard]] const std::string& status() const { return status_; }

        // A sentence about the last thing a settings key did ("Vsync: off"), until it is taken: main writes it to the console. The same sentence is shown
        // on the screen for a few seconds.
        [[nodiscard]] std::string takeNotice() { return std::exchange(notice_, {}); }

    private:
        void handleKeys();
        void collectCoins();
        void checkHazards();
        void playEndSounds();
        void showState();
        void drawDebugShapes();
        void drawHud(float deltaTime);

        Lens::Engine& engine_;
        RoundConfig config_;
        uint32_t seed_;
        Palette palette_;
        Rules rules_;
        Controls controls_; // defined before the world is built: the player's controller reads them
        Sounds sounds_;     // likewise: the crates knock with them
        World world_;
        SettingsKeys settingsKeys_;
        Phase lastPhase_{Phase::Playing}; // the phase of the last frame: the win and lose sounds play once, when it changes
        std::string status_;
        std::string notice_;
        std::string shownNotice_; // what the screen shows at the bottom...
        float noticeLeft_{0.0f};  // ...and for how many more seconds
    };

} // Collector
