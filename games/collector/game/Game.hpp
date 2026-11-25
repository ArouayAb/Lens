#pragma once

#include <cstdint>
#include <lens/lens.hpp>
#include <string>
#include <utility>
#include "Level.hpp"
#include "Palette.hpp"
#include "Rules.hpp"
#include "SettingsKeys.hpp"
#include "World.hpp"

namespace Collector {

    struct GameConfig {
        uint32_t seed{1};
        std::string assetDir; // where floor.jpg is; empty = generate a plain floor instead
        std::string settingsFile; // where F5 saves and F9 loads the engine settings; empty = no file
        LevelConfig level;
        RulesConfig rules;
    };

    // Ties the three parts together every frame:
    //   Rules  decides what the events mean (score, lives, time, win or lose),
    //   World  holds the entities,
    //   Game   watches the world for events (a pickup, a hit) and tells the rules, then shows the result.
    // It also reads the keys that are about the game itself: R restarts, Escape quits, and the settings keys (see SettingsKeys).
    class Game {
    public:
        Game(Lens::Engine& engine, const GameConfig& config);

        // Call once per frame, after the scripts have moved things (Engine::run does that for its callback).
        void update(float deltaTime);

        // Starts a new round with the next level (the seed goes up by one).
        void restart();

        [[nodiscard]] const Rules& rules() const { return rules_; }
        [[nodiscard]] const World& world() const { return world_; }
        [[nodiscard]] const std::string& status() const { return status_; }

        // A sentence about the last thing a settings key did ("Vsync: off"), until it is taken. The game cannot print on
        // screen (the engine has no text for games yet), so main writes it to the console.
        [[nodiscard]] std::string takeNotice() { return std::exchange(notice_, {}); }

    private:
        void handleKeys();
        void collectCoins();
        void checkHazards();
        void showState();
        void drawDebugShapes();

        Lens::Engine& engine_;
        GameConfig config_;
        uint32_t seed_;
        Palette palette_;
        Rules rules_;
        World world_;
        SettingsKeys settingsKeys_;
        std::string status_;
        std::string notice_;
    };

} // Collector
