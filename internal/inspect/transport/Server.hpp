#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "inspect/transport/Connection.hpp"

namespace Lens::Internal::Inspect {

    struct ServerConfig {
        std::string path;           // the Unix socket to listen on
        ConnectionConfig connection; // what every connection announces in hello, and the limits it keeps
    };

    // What the Server does about the thread rule of the engine: one thread of its own reads and writes the socket and does nothing else (it cuts messages, answers what needs no engine, and queues the
    // rest), and the engine's thread calls pump() between frames to run what was queued. The two share only each connection (see Connection) and a few buffers behind locks.
    //
    // The socket is for its owner alone: created with mode 0600, every client's user is checked, a socket that something listens on is never taken over (a stale file is replaced), and the file is removed
    // when the server ends. A client that goes away never harms the engine; one that does not read its answers is dropped when they pile up.
    class Server {
    public:
        // Starts listening at once. Throws std::runtime_error with what to do when it cannot: the path is too long, something already listens there, the file is not a socket, the folder is missing.
        Server(ServerConfig config, const MethodSource& methods);
        ~Server();
        Server(const Server&) = delete;
        Server& operator=(const Server&) = delete;

        // On the engine's thread, between frames: runs the requests that are waiting, and writes their answers. Another connection's requests wait while a deferred request (a step) is open, so nothing
        // runs in the middle of it. Returns how many requests were run.
        size_t pump();

        // Blocks the engine's thread, for at most `timeout`, until a client has sent something that needs it (or a client came or went). Used while paused.
        void waitForWork(std::chrono::milliseconds timeout);

        // On the engine's thread: answer the deferred request of a connection (see HandlerResult::deferred), or send it an event. Nothing happens when the connection is gone.
        void finishDeferred(uint64_t connection, const HandlerResult& result);
        void failDeferred(uint64_t connection, const Error& error);
        void sendEvent(uint64_t connection, const std::string& kind, const nlohmann::json& params);

        [[nodiscard]] size_t connectionCount() const;
        [[nodiscard]] const std::string& path() const noexcept { return config_.path; }

        // How much a client may leave unread before it is dropped, as a multiple of the largest message.
        static constexpr size_t unreadMessages = 4;
        // How many tools may be connected at once (more are closed at once: a program that opens connections without end cannot use up the engine's file descriptors).
        static constexpr size_t maxConnections = 16;
        // How many connections wait to be accepted, and how long the server's thread sleeps at most between looks at its sockets and its stop flag.
        static constexpr int acceptBacklog = 8;
        static constexpr int pollMilliseconds = 200;
        // How long the end of the server waits for answers that are not yet written to be taken by their clients.
        static constexpr int shutdownFlushMilliseconds = 500;

    private:
        struct Client;

        void ioLoop();
        void acceptClients();
        bool readClient(Client& client);
        bool writeClient(Client& client);
        void queueOutput(Client& client, std::string text);
        void wakeIo();
        void signalWork();
        [[nodiscard]] std::vector<std::shared_ptr<Client>> snapshot() const;
        [[nodiscard]] std::shared_ptr<Client> find(uint64_t connection) const;

        ServerConfig config_;
        const MethodSource& methods_;
        RoleArbiter arbiter_;
        int listenFd_{-1};
        int wakeRead_{-1};
        int wakeWrite_{-1};
        std::atomic<bool> stopping_{false};
        std::thread io_;

        mutable std::mutex clientsMutex_;
        std::vector<std::shared_ptr<Client>> clients_;
        uint64_t nextConnection_{1};

        std::mutex workMutex_;
        std::condition_variable work_;
        uint64_t workSignals_{0};
        uint64_t workSeen_{0};
        std::atomic<uint64_t> eventSequence_{0};
    };

} // Lens::Internal::Inspect
