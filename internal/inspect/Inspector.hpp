#pragma once

#include <chrono>
#include <memory>
#include <string>
#include "inspect/methods/MethodTable.hpp"
#include "inspect/transport/Server.hpp"
#include "inspect/session/Session.hpp"
#include "inspect/session/SessionHost.hpp"

namespace Lens::Internal::Inspect {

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
        Inspector(InspectorConfig config, SessionHost& host);

        // Call at the start of every frame. Returns when the engine should run the frame (or quit: check quitRequested).
        void atFrameStart();

        [[nodiscard]] Session& session() noexcept { return session_; }
        [[nodiscard]] Server& server() noexcept { return *server_; }

        // How long the engine sleeps at most between two looks at its requests while it is held.
        static constexpr std::chrono::milliseconds heldWait{10};

    private:
        SessionHost& host_;
        bool waitAtStart_;
        bool started_{false};
        Session session_;
        MethodTable methods_;
        std::unique_ptr<Server> server_;
    };

} // Lens::Internal::Inspect
