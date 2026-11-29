#include "zoom/server/transport/Server.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <stdexcept>

namespace Zoom {

    struct Server::Client {
        int fd{-1};
        std::unique_ptr<Connection> connection;
        std::mutex outMutex;
        std::string out;        // framed text waiting to be written
        std::atomic<bool> dead{false};
    };

    namespace {

        std::string describeErrno(const std::string& what) { return what + ": " + std::strerror(errno); }

        void setNonBlocking(int fd)
        {
            const int flags = fcntl(fd, F_GETFL, 0);
            if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) throw std::runtime_error(describeErrno("cannot make the inspection socket non-blocking"));
            fcntl(fd, F_SETFD, FD_CLOEXEC);
#if defined(SO_NOSIGPIPE)
            const int on = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)); // a client that left gives an error from send, not a signal that ends the program
#endif
        }

#if defined(MSG_NOSIGNAL)
        constexpr int sendFlags = MSG_NOSIGNAL;
#else
        constexpr int sendFlags = 0;
#endif

        // The user of the client at the other end of a Unix socket, or false when the system cannot say (which is refused).
        bool sameUser(int fd)
        {
#if defined(__linux__)
            ucred credentials{};
            socklen_t size = sizeof(credentials);
            if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0) return false;
            return credentials.uid == geteuid();
#else
            uid_t user = 0;
            gid_t group = 0;
            if (getpeereid(fd, &user, &group) != 0) return false;
            return user == geteuid();
#endif
        }

        sockaddr_un addressOf(const std::string& path)
        {
            sockaddr_un address{};
            if (path.empty()) throw std::runtime_error("the inspection socket needs a path: give --inspect a file name, for example --inspect /tmp/lens.sock");
            if (path.size() >= sizeof(address.sun_path)) {
                throw std::runtime_error("the inspection socket path is too long (" + std::to_string(path.size()) + " characters, at most " + std::to_string(sizeof(address.sun_path) - 1) + "): use a shorter one, for example /tmp/lens.sock");
            }
            address.sun_family = AF_UNIX;
            std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
            return address;
        }

        // Makes the way free for a new socket at `path`: nothing there is fine, a socket nobody listens on is a leftover and is removed, anything else is refused.
        void clearPath(const std::string& path, const sockaddr_un& address)
        {
            struct stat info {};
            if (lstat(path.c_str(), &info) != 0) {
                if (errno == ENOENT) return;
                throw std::runtime_error(describeErrno("cannot look at " + path));
            }
            if (!S_ISSOCK(info.st_mode)) throw std::runtime_error(path + " exists and is not a socket: choose another path for --inspect, or remove the file");
            const int probe = socket(AF_UNIX, SOCK_STREAM, 0);
            if (probe < 0) throw std::runtime_error(describeErrno("cannot make a socket"));
            const int connected = connect(probe, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
            close(probe);
            if (connected == 0) throw std::runtime_error("another program is already listening on " + path + ": choose another path for --inspect");
            if (unlink(path.c_str()) != 0) throw std::runtime_error(describeErrno("cannot remove the old socket " + path));
        }

    } // namespace

    Server::Server(ServerConfig config, const MethodSource& methods) : config_(std::move(config)), methods_(methods)
    {
        const sockaddr_un address = addressOf(config_.path);
        clearPath(config_.path, address);

        listenFd_ = socket(AF_UNIX, SOCK_STREAM, 0);
        if (listenFd_ < 0) throw std::runtime_error(describeErrno("cannot make the inspection socket"));
        int pipes[2] = {-1, -1};
        try {
            if (bind(listenFd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) throw std::runtime_error(describeErrno("cannot listen on " + config_.path + " (is the folder there?)"));
            if (chmod(config_.path.c_str(), 0600) != 0) throw std::runtime_error(describeErrno("cannot restrict " + config_.path + " to its owner"));
            if (listen(listenFd_, acceptBacklog) != 0) throw std::runtime_error(describeErrno("cannot listen on " + config_.path));
            setNonBlocking(listenFd_);
            if (pipe(pipes) != 0) throw std::runtime_error(describeErrno("cannot make the wake-up pipe"));
            wakeRead_ = pipes[0];
            wakeWrite_ = pipes[1];
            setNonBlocking(wakeRead_);
            setNonBlocking(wakeWrite_);
        } catch (...) {
            if (pipes[0] >= 0) close(pipes[0]);
            if (pipes[1] >= 0) close(pipes[1]);
            close(listenFd_);
            unlink(config_.path.c_str());
            throw;
        }
        io_ = std::thread([this] { ioLoop(); });
    }

    Server::~Server()
    {
        stopping_ = true;
        wakeIo();
        if (io_.joinable()) io_.join();
        {
            std::lock_guard lock(clientsMutex_);
            // The answers the engine queued just before it ended (the answer to session.quit is the usual one) have not necessarily been written: give them a moment, so that the tool is told.
            const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(shutdownFlushMilliseconds);
            for (const auto& client : clients_) {
                while (!client->dead && !client->out.empty() && std::chrono::steady_clock::now() < until) {
                    if (!writeClient(*client)) break;
                    if (client->out.empty()) break;
                    pollfd wait{client->fd, POLLOUT, 0};
                    poll(&wait, 1, flushPollMilliseconds);
                }
                close(client->fd);
            }
            clients_.clear();
        }
        close(listenFd_);
        close(wakeRead_);
        close(wakeWrite_);
        unlink(config_.path.c_str());
    }

    void Server::wakeIo()
    {
        const char byte = 1;
        const ssize_t written = write(wakeWrite_, &byte, 1);
        static_cast<void>(written); // a full pipe means the thread is going to wake anyway
    }

    void Server::signalWork()
    {
        {
            std::lock_guard lock(workMutex_);
            ++workSignals_;
        }
        work_.notify_all();
    }

    void Server::waitForWork(std::chrono::milliseconds timeout)
    {
        std::unique_lock lock(workMutex_);
        work_.wait_for(lock, timeout, [this] { return workSignals_ != workSeen_; });
        workSeen_ = workSignals_;
    }

    std::vector<std::shared_ptr<Server::Client>> Server::snapshot() const
    {
        std::lock_guard lock(clientsMutex_);
        return clients_;
    }

    std::shared_ptr<Server::Client> Server::find(uint64_t connection) const
    {
        std::lock_guard lock(clientsMutex_);
        for (const auto& client : clients_) {
            if (client->connection->id() == connection) return client;
        }
        return nullptr;
    }

    size_t Server::connectionCount() const
    {
        std::lock_guard lock(clientsMutex_);
        return clients_.size();
    }

    void Server::queueOutput(Client& client, std::string text)
    {
        {
            std::lock_guard lock(client.outMutex);
            client.out += text;
            if (client.out.size() > config_.connection.limits.maxMessageBytes * unreadMessages) client.dead = true; // it does not read: drop it, do not grow without end
        }
        wakeIo();
    }

    size_t Server::pump()
    {
        // Nothing is waiting, or a step is open (nothing else runs until it is answered): two atomic reads, no lock and no allocation. This is what keeps the Armed mode free of work.
        if (deferredOpen_.load(std::memory_order_acquire) || !pending_.exchange(false, std::memory_order_acq_rel)) return 0;
        size_t ran = 0;
        for (const auto& client : snapshot()) {
            if (client->dead) continue;
            const auto answers = client->connection->runPending();
            ran += answers.size();
            for (const std::string& text : answers) queueOutput(*client, text);
            if (client->connection->hasDeferred()) {
                deferredOpen_.store(true, std::memory_order_release); // it began a step: the other connections wait for it
                break;
            }
        }
        return ran;
    }

    void Server::deferredAnswered()
    {
        deferredOpen_.store(false, std::memory_order_release);
        pending_.store(true, std::memory_order_release); // what was held back behind it can run now
    }

    void Server::finishDeferred(uint64_t connection, const HandlerResult& result)
    {
        deferredAnswered(); // also when the client is gone: the step is over either way
        if (const auto client = find(connection)) {
            std::string text = client->connection->finishDeferred(result);
            if (!text.empty()) queueOutput(*client, std::move(text));
        }
    }

    void Server::failDeferred(uint64_t connection, const Error& error)
    {
        deferredAnswered();
        if (const auto client = find(connection)) {
            std::string text = client->connection->failDeferred(error);
            if (!text.empty()) queueOutput(*client, std::move(text));
        }
    }

    bool Server::sendEvent(uint64_t connection, const std::string& kind, const nlohmann::json& params)
    {
        const auto client = find(connection);
        if (!client) return false;
        std::string text = client->connection->event(config_.sequence ? config_.sequence() : ++eventSequence_, kind, params);
        if (!text.empty()) queueOutput(*client, std::move(text));
        return true;
    }

    void Server::broadcastEvent(uint64_t sequence, const std::string& kind, const nlohmann::json& params)
    {
        std::vector<std::shared_ptr<Client>> all;
        {
            std::lock_guard lock(clientsMutex_);
            all = clients_;
        }
        for (const auto& client : all) {
            std::string text = client->connection->event(sequence, kind, params);
            if (!text.empty()) queueOutput(*client, std::move(text));
        }
    }

    void Server::acceptClients()
    {
        for (;;) {
            const int fd = accept(listenFd_, nullptr, nullptr);
            if (fd < 0) return; // nothing more now (non-blocking), or an error that the next round meets again
            if (!sameUser(fd) || connectionCount() >= maxConnections) {
                close(fd);
                continue;
            }
            try {
                setNonBlocking(fd);
            } catch (const std::exception&) {
                close(fd);
                continue;
            }
            auto client = std::make_shared<Client>();
            client->fd = fd;
            {
                std::lock_guard lock(clientsMutex_);
                client->connection = std::make_unique<Connection>(nextConnection_++, config_.connection, methods_, arbiter_,
                                                                  std::make_unique<LineFraming>(config_.connection.limits.maxMessageBytes), std::make_unique<Base64BlobEncoder>());
                clients_.push_back(std::move(client));
            }
            signalWork();
        }
    }

    bool Server::readClient(Client& client)
    {
        uint8_t buffer[readChunkBytes];
        for (;;) {
            const ssize_t count = read(client.fd, buffer, sizeof(buffer));
            if (count > 0) {
                for (std::string& text : client.connection->receive({buffer, static_cast<size_t>(count)})) queueOutput(client, std::move(text));
                if (client.connection->pendingCount() > 0) {
                    pending_.store(true, std::memory_order_release);
                    signalWork();
                }
                if (static_cast<size_t>(count) < sizeof(buffer)) return true;
            } else if (count == 0) {
                return false; // the client closed
            } else {
                return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
            }
        }
    }

    bool Server::writeClient(Client& client)
    {
        std::lock_guard lock(client.outMutex);
        while (!client.out.empty()) {
            const ssize_t count = send(client.fd, client.out.data(), client.out.size(), sendFlags);
            if (count > 0) {
                client.out.erase(0, static_cast<size_t>(count));
            } else {
                return count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR);
            }
        }
        return true;
    }

    void Server::buildPollSet()
    {
        {
            std::lock_guard lock(clientsMutex_);
            roundClients_ = clients_; // assigned into what is already there: no allocation unless a client came
        }
        pollSet_.clear();
        pollSet_.push_back({wakeRead_, POLLIN, 0});
        pollSet_.push_back({listenFd_, POLLIN, 0});
        for (const auto& client : roundClients_) {
            short events = POLLIN;
            {
                std::lock_guard lock(client->outMutex);
                if (!client->out.empty()) events |= POLLOUT;
            }
            pollSet_.push_back({client->fd, events, 0});
        }
    }

    // Reads what came and writes what is waiting, for each client of this round. Returns whether any client went away.
    bool Server::serviceClients()
    {
        bool anyGone = false;
        for (size_t i = 0; i < roundClients_.size(); ++i) {
            Client& client = *roundClients_[i];
            const short revents = pollSet_[i + 2].revents;
            bool alive = !client.dead;
            if (alive && (revents & (POLLIN | POLLHUP | POLLERR))) alive = readClient(client);
            if (alive && !writeClient(client)) alive = false;
            if (!alive) {
                client.dead = true;
                anyGone = true;
            }
        }
        return anyGone;
    }

    void Server::removeDeadClients()
    {
        std::vector<std::shared_ptr<Client>> gone;
        {
            std::lock_guard lock(clientsMutex_);
            for (auto it = clients_.begin(); it != clients_.end();) {
                if ((*it)->dead) {
                    gone.push_back(*it);
                    it = clients_.erase(it);
                } else {
                    ++it;
                }
            }
        }
        for (const auto& client : gone) close(client->fd);
        signalWork(); // a seat may be free, and the engine may be waiting
    }

    void Server::ioLoop()
    {
        while (!stopping_) {
            buildPollSet();
            if (poll(pollSet_.data(), static_cast<nfds_t>(pollSet_.size()), pollMilliseconds) < 0 && errno != EINTR) continue;
            if (stopping_) break;
            if (pollSet_[0].revents & POLLIN) {
                char drain[wakeDrainBytes];
                while (read(wakeRead_, drain, sizeof(drain)) > 0) {}
            }
            if (pollSet_[1].revents & POLLIN) acceptClients();
            if (serviceClients()) removeDeadClients();
        }
    }

} // Zoom
