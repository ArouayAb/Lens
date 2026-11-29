#pragma once

#include <chrono>
#include <memory>
#include <string>
#include "zoom/server/analyze/AnalyzeMethods.hpp"
#include "zoom/server/events/EventLog.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/transport/Server.hpp"
#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/session/Session.hpp"
#include "zoom/server/session/SessionHost.hpp"
#include "zoom/server/plan/PlanRunner.hpp"
#include "zoom/server/world/WorldHost.hpp"
#include "zoom/server/trace/TracePins.hpp"
#include "zoom/server/trace/TraceSubscriptions.hpp"

namespace Zoom {

    // What the engine can tell and show, each optional: a method group is registered only for the hosts that are given.
    struct InspectorHosts {
        FrameHost* frames{nullptr};          // an engine that can draw: the methods that capture, measure and compare with goldens
        TraceHost* trace{nullptr};           // an engine that tells of its decisions as records: the trace methods
        ThumbnailHost* thumbnails{nullptr};  // an engine that keeps frame thumbnails: the analyze methods and assert.stable
        WorldHost* world{nullptr};           // an engine that can show and change its scene: the world, scene, assets and camera methods
    };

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
        Inspector(InspectorConfig config, SessionHost& host, InspectorHosts hosts = {});

        // Call at the start of every frame. Returns when the engine should run the frame (or quit: check quitRequested).
        void atFrameStart();

        // What the engine says about itself, for the clients that read it later; shared, so that something that writes to it from another thread (the log's tap) keeps it alive. Safe to write to from any thread.
        [[nodiscard]] std::shared_ptr<EventLog> eventLog() const { return log_; }
        // Keeps an event (`state`, `hitch`...) and pushes it to the connected clients at the next inspection point. Safe to call from any thread.
        void emit(const std::string& kind, nlohmann::json data) { log_->events().append(kind, std::move(data)); }

        // What the last inspection point cost the engine's thread, in milliseconds: running the requests and pushing the events (`pump`), and sending the trace subscriptions (`trace`). The time spent holding
        // the engine, waiting for the tool, is not work and is not here: a paused engine does not look slow.
        struct Work {
            double pumpMs{0.0};
            double traceMs{0.0};
        };
        [[nodiscard]] Work lastWork() const noexcept { return lastWork_; }

        [[nodiscard]] Session& session() noexcept { return session_; }
        [[nodiscard]] Server& server() noexcept { return *server_; }

        // How long the engine sleeps at most between two looks at its requests while it is held.
        static constexpr std::chrono::milliseconds heldWait{10};
        // How many events are pushed to the clients in one go.
        static constexpr size_t pushBatch = 100;

    private:
        // Tells the session's state when it changed, and pushes the events that are new to the connected clients.
        void publish();

        SessionHost& host_;
        std::shared_ptr<EventLog> log_; // before the server: its connections read from it
        uint64_t pushedThrough_{0};      // the number of the last event pushed
        RunMode lastMode_{RunMode::Running};
        Work lastWork_;
        TraceHost* trace_;
        WorldHost* world_;
        TraceSubscriptions subscriptions_;
        TracePins pins_;
        std::unique_ptr<PlanRunner> plan_; // made after the method table: it runs the handlers in it
        bool waitAtStart_;
        bool started_{false};
        Session session_;
        MethodTable methods_;
        std::unique_ptr<Server> server_;
    };

} // Zoom
