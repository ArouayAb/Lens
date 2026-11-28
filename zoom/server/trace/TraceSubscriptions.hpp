#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "zoom/server/trace/TraceHost.hpp"
#include "zoom/server/transport/Server.hpp"

namespace Zoom {

    // Who has asked to be told of the records of every new frame (`trace.subscribe`), and what. One subscription for each connection; asking again replaces it, and asking for no topic ends it. At the start of every
    // frame the new records are sent to each subscriber as a `trace` event. An event holds at most maxEventRecords records and says when there were more.
    class TraceSubscriptions {
    public:
        static constexpr size_t maxEventRecords = 500;
        static constexpr size_t maxSubscribers = Server::maxConnections; // as many as there can be connections

        // Starts, replaces or (with no topic) ends the subscription of `connection`, from the frame after the newest the host remembers. Returns false when there are too many subscribers.
        bool subscribe(uint64_t connection, TraceQuery what, const TraceHost& host);
        [[nodiscard]] bool has(uint64_t connection) const { return subscriptions_.count(connection) != 0; }
        [[nodiscard]] size_t count() const { return subscriptions_.size(); }

        // How an event reaches a connection (the server's `sendEvent`; a test records them). Returns false when the connection is gone.
        using Send = std::function<bool(uint64_t connection, const std::string& kind, const nlohmann::json& params)>;

        // On the engine's thread, at the start of a frame: sends each subscriber the records that came since its last event. A subscriber whose connection is gone is dropped (it cannot ask to end).
        void publish(const TraceHost& host, const Send& send);

    private:
        struct Subscription {
            TraceQuery what;
            std::optional<uint64_t> sentThrough; // the last frame told
        };
        std::map<uint64_t, Subscription> subscriptions_;
    };

} // Zoom
