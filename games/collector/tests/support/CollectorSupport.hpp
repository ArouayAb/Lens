#pragma once

// Helpers of Collector's tests: an engine with no window, and the ways a test moves the game along.

#include <chrono>
#include <string>
#include <thread>
#include <doctest/doctest.h>
#include <lens/lens.hpp>
#include "game/Round.hpp"
#include "game/SettingsKeys.hpp"

using namespace Collector;

namespace CollectorTest {

    // An engine with no window that draws nothing: everything the game does to the scene can be checked.
    // `settingsFile`: the engine's settings file (empty for none; it must outlive the engine's creation only).
    inline Lens::Ptr<Lens::Engine> makeEngine(bool developerTools = true, const std::string& settingsFile = "")
    {
        Lens::EngineConfig config;
        if (!settingsFile.empty()) config.settingsFile = settingsFile.c_str();
        config.headless = true;
        config.device.backend = Lens::Backend::Null;
        config.settings.developer.enabled = developerTools; // most tests use the settings keys, which need them
        return Lens::Engine::create(config);
    }

    // Puts the player on top of an entity.
    inline void movePlayerTo(Lens::Engine& engine, const Round& game, Lens::EntityId target)
    {
        engine.scene().transform(game.world().player()).position = engine.scene().transform(target).position;
    }

    inline void runFrames(Lens::Engine& engine, int frames)
    {
        for (int i = 0; i < frames; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10)); // entities need a bit of time to pass
            REQUIRE(engine.beginFrame());
            engine.endFrame();
        }
    }

    // Presses a key for one frame, as the window would, and returns what the settings keys said.
    inline std::string pressSettingsKey(Lens::Engine& engine, SettingsKeys& keys, Lens::Key key)
    {
        engine.inputSink().keyEvent(key, true);
        std::string said = keys.update();
        engine.inputSink().keyEvent(key, false);
        REQUIRE(engine.beginFrame());
        engine.endFrame(); // the end of the frame forgets what was pressed
        return said;
    }

} // namespace CollectorTest
