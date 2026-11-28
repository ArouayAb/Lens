#include "engine/app/GameRegistry.hpp"

#include <mutex>
#include "util/diagnostics/Errors.hpp"
#include "util/files/Text.hpp"

namespace Lens::Internal {

    namespace {

        struct Registry {
            std::mutex mutex;
            GameType type;
        };

        Registry& registry()
        {
            static Registry instance; // made on first use, so a registration before main() finds it ready
            return instance;
        }

    } // namespace

    GameType registeredGameType()
    {
        const std::lock_guard lock(registry().mutex);
        GameType type = registry().type;
        return type;
    }

    GamePtr createRegisteredGame()
    {
        const GameType type = registeredGameType();
        GamePtr game;
        if (type.factory != nullptr) game.reset(type.factory());
        return game;
    }

    void clearRegisteredGameType()
    {
        const std::lock_guard lock(registry().mutex);
        registry().type = {};
    }

} // Lens::Internal

namespace Lens {

    bool registerGameType(const char* name, GameFactory factory)
    {
        if (factory == nullptr) {
            Internal::setLastError("registerGameType needs a factory");
            return false;
        }
        Internal::Registry& registry = Internal::registry();
        const std::lock_guard lock(registry.mutex);
        registry.type = {Internal::textOf(name), factory};
        return true;
    }

} // Lens
