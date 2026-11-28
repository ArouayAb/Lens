#pragma once

// What the tests of the inspection server share: a folder with a short name for the socket (a Unix socket's path may not be longer than about 100 characters), and a client that talks to the server the
// way a tool would, lines out and lines in.
#include <doctest/doctest.h>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace LensTest {

    struct SocketFolder {
        std::filesystem::path path;
        SocketFolder()
        {
            char name[] = "/tmp/lenstXXXXXX";
            REQUIRE(mkdtemp(name) != nullptr);
            path = name;
        }
        ~SocketFolder()
        {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
        [[nodiscard]] std::string socket() const { return (path / "s").string(); }
    };

    class InspectClient {
    public:
        using Json = nlohmann::json;
        using Milliseconds = std::chrono::milliseconds;

        explicit InspectClient(const std::string& path)
        {
            fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
            REQUIRE(fd_ >= 0);
            sockaddr_un address{};
            address.sun_family = AF_UNIX;
            std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
            REQUIRE(::connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
#if defined(SO_NOSIGPIPE)
            const int on = 1;
            ::setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)); // writing to a server that dropped us is an error to check, not a signal that ends the test
#endif
        }
        ~InspectClient() { disconnect(); }
        InspectClient(const InspectClient&) = delete;
        InspectClient& operator=(const InspectClient&) = delete;

        void disconnect()
        {
            if (fd_ >= 0) ::close(fd_);
            fd_ = -1;
        }

        void send(const std::string& text) const { sendRaw(text + "\n"); }
        void sendRaw(const std::string& bytes) const { REQUIRE(trySend(bytes)); }
        // False when the server is gone or has dropped this client.
        [[nodiscard]] bool trySend(const std::string& bytes) const { return ::write(fd_, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size()); }

        // The next line as JSON, or nothing when none comes in time (or the server closed the connection).
        std::optional<Json> read(Milliseconds timeout = Milliseconds(2000))
        {
            const auto end = std::chrono::steady_clock::now() + timeout;
            for (;;) {
                if (const size_t newline = buffered_.find('\n'); newline != std::string::npos) {
                    const std::string line = buffered_.substr(0, newline);
                    buffered_.erase(0, newline + 1);
                    return Json::parse(line);
                }
                const auto left = std::chrono::ceil<Milliseconds>(end - std::chrono::steady_clock::now()); // rounded up: a wait of 1 ms still looks once
                if (left.count() <= 0) return std::nullopt;
                pollfd wait{fd_, POLLIN, 0};
                if (::poll(&wait, 1, static_cast<int>(left.count())) <= 0) return std::nullopt;
                char chunk[4096];
                const ssize_t count = ::read(fd_, chunk, sizeof(chunk));
                if (count <= 0) return std::nullopt;
                buffered_.append(chunk, static_cast<size_t>(count));
            }
        }

        // The next answer (a message with an id), keeping the events that come before it in `events`.
        Json answer(std::vector<Json>* events = nullptr, Milliseconds timeout = Milliseconds(5000))
        {
            for (;;) {
                const auto line = read(timeout);
                REQUIRE(line.has_value());
                if (line->contains("id")) return *line;
                if (events != nullptr) events->push_back(*line);
            }
        }

        Json call(const std::string& request, std::vector<Json>* events = nullptr)
        {
            send(request);
            return answer(events);
        }

        // hello as the controller; fails the test when the seat is not given.
        void controller()
        {
            const Json hello = call(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"controller"}})");
            REQUIRE(hello["result"]["role"] == "controller");
        }

        // True once the server has closed the connection.
        bool closed(Milliseconds timeout = Milliseconds(2000))
        {
            const auto end = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < end) {
                pollfd wait{fd_, POLLIN, 0};
                if (::poll(&wait, 1, 50) > 0) {
                    char chunk[256];
                    if (::read(fd_, chunk, sizeof(chunk)) <= 0) return true;
                }
            }
            return false;
        }

    private:
        int fd_{-1};
        std::string buffered_;
    };

} // LensTest
