#pragma once

#include <chrono>
#include <memory>
#include <string>
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/transport/Server.hpp"
#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/session/Session.hpp"
#include "zoom/server/session/SessionHost.hpp"
#include "zoom/server/trace/TraceSubscriptions.hpp"

namespace Zoom {

    struct InspectorConfig {
        std::string socketPath;
        bool waitAtStart{false}; // hold the engine at frame 0 until a client lets it run
        ConnectionConfig connection;
    };

    // The inspection server of one engine, as the engine uses it: it makes the method table, the session and the server, and the engine calls atFrameStart() at the start of every frame. That is the
    // inspection point: the requests that arrived are run there, on the engine's thread, between two frames, so a request never sees a half-built frame. While the engine is held it stays there, running
    // requests and keeping the window alive, until it is told to run, to step, or to quit.
    class Inspector {
    public:
        // Throws std::runtime_error with what to do when the socket cannot be made.
        // `frames` is optional: an engine that can draw gives it, and the methods that capture and measure are registered; without it there are none.
        // `trace` is optional too: an engine that tells of its decisions as records gives it, and the trace methods are registered; without it there are none.
        Inspector(InspectorConfig config, SessionHost& host, FrameHost* frames = nullptr, TraceHost* trace = nullptr);

        // Call at the start of every frame. Returns when the engine should run the frame (or quit: check quitRequested).
        void atFrameStart();

        [[nodiscard]] Session& session() noexcept { return session_; }
        [[nodiscard]] Server& server() noexcept { return *server_; }

        // How long the engine sleeps at most between two looks at its requests while it is held.
        static constexpr std::chrono::milliseconds heldWait{10};

    private:
        SessionHost& host_;
        TraceHost* trace_;
        TraceSubscriptions subscriptions_;
        bool waitAtStart_;
        bool started_{false};
        Session session_;
        MethodTable methods_;
        std::unique_ptr<Server> server_;
    };

} // Zoom
