#pragma once

#include <lens/Game.hpp>
#include "util/Log.hpp"
#include <memory>
#include <string>

namespace Lens::Internal {

    // Calls Game::release() instead of delete: the object belongs to the module that made it.
    struct GameReleaser {
        void operator()(Game* game) const noexcept
        {
            if (game != nullptr) game->release();
        }
    };
    using GamePtr = std::unique_ptr<Game, GameReleaser>;

    // The game of this program, made known by LENS_GAME (registerGameType) while the program started. Nothing if there is none.
    struct GameType {
        std::string name;
        GameFactory factory{nullptr};
    };
    [[nodiscard]] GameType registeredGameType();

    // Makes the game, or returns null if the program has none.
    [[nodiscard]] GamePtr createRegisteredGame();

    // Forgets the registered game (for tests; a program never does).
    void clearRegisteredGameType();

} // Lens::Internal
