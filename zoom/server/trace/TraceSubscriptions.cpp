#include "zoom/server/trace/TraceSubscriptions.hpp"

#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    bool TraceSubscriptions::subscribe(uint64_t connection, TraceQuery what, const TraceHost& host)
    {
        if (what.topics.empty()) {
            subscriptions_.erase(connection);
            return true;
        }
        if (subscriptions_.count(connection) == 0 && subscriptions_.size() >= maxSubscribers) return false;
        what.limit = maxEventRecords;
        what.from.reset();
        what.to.reset();
        // Only frames that come after this call are told: what is already there is for `trace.query`.
        subscriptions_[connection] = {std::move(what), host.query({{}, std::nullopt, std::nullopt, std::nullopt, {}, 1}).lastFrame};
        return true;
    }

    void TraceSubscriptions::publish(const TraceHost& host, const Send& send)
    {
        for (auto it = subscriptions_.begin(); it != subscriptions_.end();) {
            auto& [connection, subscription] = *it;
            TraceQuery query = subscription.what;
            if (subscription.sentThrough) query.from = *subscription.sentThrough + 1;
            const TraceAnswer answer = host.query(query);
            bool gone = false;
            if (answer.lastFrame && !(subscription.sentThrough && *answer.lastFrame <= *subscription.sentThrough)) { // a new frame
                subscription.sentThrough = answer.lastFrame;
                // A frame with nothing to say is not an event.
                if (!answer.records.empty()) gone = !send(connection, "trace", {{"lastFrame", uint64Text(*answer.lastFrame)}, {"records", answer.records}, {"truncated", answer.truncated}});
            }
            it = gone ? subscriptions_.erase(it) : std::next(it);
        }
    }

} // Zoom
