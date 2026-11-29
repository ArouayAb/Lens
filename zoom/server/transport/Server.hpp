#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <poll.h>
#include <thread>
#include <vector>
#include "zoom/server/transport/Connection.hpp"

namespace Zoom {

    struct ServerConfig {
        ServerConfig(std::string path, ConnectionConfig connection = {}, std::function<uint64_t()> sequence = {}) : path(std::move(path)), connection(std::move(connection)), sequence(std::move(sequence)) {}
        std::string path;           // the Unix socket to listen on
        ConnectionConfig connection; // what every connection announces in hello, and the limits it keeps
        // Where the numbers of the events come from, so that the events of the ring and the ones that are only sent (and the progress of a step) share one counter; none: the server counts its own.
        std::function<uint64_t()> sequence;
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

        // On the engine's thread, between frames: runs the requests that are waiting, and writes their answers. When none is waiting it is two atomic reads: no lock is taken and nothing is allocated. Another connection's requests wait while a deferred request (a step) is open, so nothing
        // runs in the middle of it. Returns how many requests were run.
        size_t pump();

        // Blocks the engine's thread, for at most `timeout`, until a client has sent something that needs it (or a client came or went). Used while paused.
        void waitForWork(std::chrono::milliseconds timeout);

        // On the engine's thread: answer the deferred request of a connection (see HandlerResult::deferred), or send it an event. Nothing happens when the connection is gone.
        void finishDeferred(uint64_t connection, const HandlerResult& result);
        void failDeferred(uint64_t connection, const Error& error);
        // Returns false when the connection is gone (so that whoever keeps a list of listeners can drop it).
        // Whether the connection is still there (the engine learns that a client has gone by asking).
        [[nodiscard]] bool connected(uint64_t connection) const { return find(connection) != nullptr; }
        bool sendEvent(uint64_t connection, const std::string& kind, const nlohmann::json& params);
        // Sends the same event, with the number `sequence`, to every client that has said hello (the events that are kept: they have their number already).
        void broadcastEvent(uint64_t sequence, const std::string& kind, const nlohmann::json& params);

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
        // How long the end of the server sleeps between two tries to write to a client that is slow to read, how much it reads from a socket at once, and how much of the wake-up pipe it empties at once.
        static constexpr int flushPollMilliseconds = 20;
        static constexpr size_t readChunkBytes = 64 * 1024;
        static constexpr size_t wakeDrainBytes = 64;

    private:
        struct Client;

        void ioLoop();
        // The three jobs of one round of the server's thread: say which sockets to wait for, read and write the ones that are ready, and forget the clients that went away.
        void buildPollSet();
        bool serviceClients();
        void removeDeadClients();
        void acceptClients();
        bool readClient(Client& client);
        bool writeClient(Client& client);
        void queueOutput(Client& client, std::string text);
        void wakeIo();
        void signalWork();
        void deferredAnswered();
        [[nodiscard]] std::vector<std::shared_ptr<Client>> snapshot() const;
        [[nodiscard]] std::shared_ptr<Client> find(uint64_t connection) const;

        ServerConfig config_;
        const MethodSource& methods_;
        RoleArbiter arbiter_;
        int listenFd_{-1};
        int wakeRead_{-1};
        int wakeWrite_{-1};
        std::atomic<bool> stopping_{false};
        // What makes pump() free when there is nothing to do: set by the server's thread when a request has been queued, and by the engine's thread while a request is deferred (a step), which holds the others back.
        std::atomic<bool> pending_{false};
        std::atomic<bool> deferredOpen_{false};
        std::thread io_;

        // Kept between rounds of the server's thread, so that an idle round allocates nothing (the Armed mode does no work, and that includes the thread that waits for the sockets). Only the server's thread touches them.
        std::vector<pollfd> pollSet_;
        std::vector<std::shared_ptr<Client>> roundClients_;

        mutable std::mutex clientsMutex_;
        std::vector<std::shared_ptr<Client>> clients_;
        uint64_t nextConnection_{1};

        std::mutex workMutex_;
        std::condition_variable work_;
        uint64_t workSignals_{0};
        uint64_t workSeen_{0};
        std::atomic<uint64_t> eventSequence_{0};
    };

} // Zoom
