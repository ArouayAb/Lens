#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "zoom/server/events/WarningSource.hpp"
#include "zoom/server/protocol/Framing.hpp"
#include "zoom/server/protocol/Message.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/transport/RoleArbiter.hpp"

namespace Zoom {

    // What the engine tells a client about itself in `hello`.
    struct EngineDescription {
        std::string version;
        std::string backend;
        std::string gpu;
        std::string build;
        std::vector<std::string> modes;   // the inspect modes the engine has (Armed, Watch, ...), when it has any
    };

    struct ConnectionConfig {
        Limits limits;
        EngineDescription engine;
        // Where the answers get their `warnings` (the engine's log since the client's last answer); none: no answer has them. Not owned: it outlives the connections.
        WarningSource* warnings{nullptr};
    };

    // One client's conversation with the engine, as a state machine that touches no socket: bytes in, bytes out. It has two sides, because the engine's rule is that its own thread alone may touch
    // the scene:
    //   * the I/O side (`receive`) runs on the thread that reads the socket. It cuts messages out of the bytes, answers at once what needs no engine (`hello`, `describe`, `cancel`, and every refusal)
    //     and queues the rest;
    //   * the engine side (`runPending`) runs the queued requests on the engine's thread, at the inspection points, one at a time in the order they came, and returns the responses to write.
    // Every string returned is a framed message, ready to write. All of it is safe to call from the two threads.
    class Connection {
    public:
        Connection(uint64_t id, const ConnectionConfig& config, const MethodSource& methods, RoleArbiter& arbiter, std::unique_ptr<Framing> framing, std::unique_ptr<BlobEncoder> blobs);
        ~Connection();
        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;

        [[nodiscard]] std::vector<std::string> receive(std::span<const uint8_t> bytes);
        [[nodiscard]] std::vector<std::string> runPending();

        // The request whose handler said `deferred` (see HandlerResult), if there is one. While it is there no other request of this connection runs, which is what makes a step atomic.
        // The two below answer it, and run on the engine's thread; each returns the framed answer, or nothing when no request is waiting.
        [[nodiscard]] bool hasDeferred() const;
        [[nodiscard]] std::string finishDeferred(const HandlerResult& result);
        [[nodiscard]] std::string failDeferred(const Error& error);

        // An event to push to this client (a notification, no id). Empty until the client has said hello.
        [[nodiscard]] std::string event(uint64_t sequence, const std::string& kind, const nlohmann::json& params) const;

        [[nodiscard]] uint64_t id() const noexcept { return id_; }
        [[nodiscard]] bool greeted() const;
        [[nodiscard]] Role role() const;
        [[nodiscard]] size_t pendingCount() const;

    private:
        struct Job {
            Request request;
            const Method* method;
            std::shared_ptr<std::atomic<bool>> cancelled;
        };

        // Takes the deferred request out, and frees its id (nothing when none is waiting).
        std::optional<Job> takeDeferred();
        std::string answer(const RequestId& id, const nlohmann::json& result, const std::vector<Blob>& blobs = {}) const;
        std::string refuse(const RequestId& id, ErrorCode code, std::string message, nlohmann::json data = nullptr) const;
        std::string refuse(const RequestId& id, const Error& error) const;
        // Each handles one request on the I/O side; they add to `out` the responses to write.
        void handle(const Request& request, std::vector<std::string>& out);
        void hello(const Request& request, std::vector<std::string>& out);
        void describe(const Request& request, std::vector<std::string>& out);
        void cancel(const Request& request, std::vector<std::string>& out);

        uint64_t id_;
        ConnectionConfig config_;
        const MethodSource& methods_;
        RoleArbiter& arbiter_;
        std::unique_ptr<Framing> framing_;
        std::unique_ptr<BlobEncoder> blobs_;

        mutable std::mutex mutex_; // guards what follows
        bool greeted_{false};
        Role role_{Role::Observer};
        std::deque<Job> queue_;
        std::optional<Job> deferred_; // the request being answered later; its place in inFlight_ stays until it is answered
        std::map<std::string, std::shared_ptr<std::atomic<bool>>> inFlight_; // by id key: queued or running
    };

} // Zoom
