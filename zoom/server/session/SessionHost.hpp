#pragma once

#include <cstdint>
#include <optional>
#include <vector>
#include "zoom/server/session/InspectMode.hpp"

namespace Zoom {

    // What the parts of the inspection server that run the session need from the engine, and nothing more: the frame counter and the clock, a way to make the clock exact, a way to quit, to keep a window
    // alive while the engine is held, and a hash of the state. The engine implements it (the adapter of the engine: internal/engine/runtime/ZoomAdapter.hpp); the tests implement it with a small fake. All of it is called on the engine's thread.
    enum class HashScope { World, Physics, All };

    class SessionHost {
    public:
        virtual ~SessionHost() = default;
        [[nodiscard]] virtual uint64_t frame() const = 0; // the number of frames that are complete
        [[nodiscard]] virtual double time() const = 0;
        [[nodiscard]] virtual double deltaTime() const = 0;
        // Every frame lasts exactly `seconds`, or with nothing the machine's clock is used.
        virtual void setManualDelta(std::optional<double> seconds) = 0;
        virtual void requestQuit() = 0;
        // Whether the engine is going to quit (asked to, or its window was closed).
        [[nodiscard]] virtual bool quitRequested() const = 0;
        // While the engine is held between frames: handle the window's events, so that it does not look frozen and can be closed.
        virtual void keepAlive() = 0;
        // A hash of the state: the same state always gives the same value (see Hash.hpp). The scope says which part.
        [[nodiscard]] virtual uint64_t hash(HashScope scope) const = 0;
        // The modes this engine can be in (see InspectMode): the ones whose work it has. Armed always; an engine that has no topics and no thumbnail yet lists only Armed.
        [[nodiscard]] virtual std::vector<InspectMode> supportedModes() const { return {InspectMode::Armed}; }
        // The client chose another mode (always one of the supported ones): turn on what it needs, turn off what it does not.
        virtual void modeChanged(InspectMode) {}
    };

} // Zoom
