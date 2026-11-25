#include "engine/GameRegistry.hpp"
#include "util/Log.hpp"

#include <mutex>
#include "util/Errors.hpp"

namespace Lens::Internal {

    namespace {

        struct Registry {
            std::mutex mutex;
            GameType type;
        };

        Registry& registry()
        {
            LENS_LOG_BEGIN(debug, "registry");
            static Registry instance; // made on first use, so a registration before main() finds it ready
            LENS_RETURN(debug, "registry", instance);
        }

    } // namespace

    GameType registeredGameType()
    {
        LENS_LOG_BEGIN(debug, "registeredGameType");
        const std::lock_guard lock(registry().mutex);
        GameType type = registry().type;
        LENS_RETURN(debug, "registeredGameType", type);
    }

    GamePtr createRegisteredGame()
    {
        LENS_LOG_BEGIN(debug, "createRegisteredGame");
        const GameType type = registeredGameType();
        GamePtr game;
        if (type.factory != nullptr) game.reset(type.factory());
        { LENS_LOG_END(debug, "createRegisteredGame", game); return game; }
    }

    void clearRegisteredGameType()
    {
        LENS_LOG_BEGIN(debug, "clearRegisteredGameType");
        const std::lock_guard lock(registry().mutex);
        registry().type = {};
        LENS_LOG_END(debug, "clearRegisteredGameType");
    }

} // Lens::Internal

namespace Lens {

    bool registerGameType(const char* name, GameFactory factory)
    {
        LENS_LOG_BEGIN(debug, "registerGameType", name, factory);
        if (factory == nullptr) {
            Internal::setLastError("registerGameType needs a factory");
            LENS_RETURN(debug, "registerGameType", false);
        }
        Internal::Registry& registry = Internal::registry();
        const std::lock_guard lock(registry.mutex);
        registry.type = {name != nullptr ? name : "", factory};
        LENS_RETURN(debug, "registerGameType", true);
    }

} // Lens
