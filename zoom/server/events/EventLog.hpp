#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include "zoom/server/events/EventRing.hpp"
#include "zoom/server/events/RateLimiter.hpp"
#include "zoom/server/events/WarningSource.hpp"

namespace Zoom {

    // What the engine says about itself, kept for the clients that come to read it: the events (`state`, `hitch`, `progress`, and the `log` events of warnings and errors) and the recent lines of the log. It is
    // the one place the protocol reads from, and it can be written to from any thread (the log is written by whatever thread has something to say).
    //
    // The log lines go in a ring of their own, so that a flood of lines does not push the events out. The `log` events are rate-limited (a trickle of `perSecond`, with a burst), and the one that goes through says how
    // many were left out since the last. The warnings an answer carries are the lines of the ring since that connection's last answer, as many as maxWarnings (the rest come with the next answer).
    class EventLog final : public WarningSource {
    public:
        static constexpr size_t eventBytes = 256 * 1024;
        static constexpr size_t eventCount = 2000;
        static constexpr size_t logBytes = 256 * 1024;
        static constexpr size_t logCount = 2000;
        static constexpr double logEventsPerSecond = 20.0;
        static constexpr double logEventBurst = 50.0;
        static constexpr size_t maxWarnings = 20;
        static constexpr size_t maxLineLength = 2000; // a longer line is cut
        static constexpr size_t maxCursors = 64;      // the connections whose place is kept (the server allows far fewer at once)

        EventLog() : events_(eventBytes, eventCount), lines_(logBytes, logCount), limiter_(logEventsPerSecond, logEventBurst) {}

        [[nodiscard]] EventRing& events() { return events_; }
        [[nodiscard]] const EventRing& events() const { return events_; }
        [[nodiscard]] const EventRing& lines() const { return lines_; }

        // A line of the engine's log (`level` is "warn" or "error": the engine gives only those, but any text is kept), `now` in seconds. Keeps it in the ring of lines, and makes a `log` event of it unless
        // too many came too fast.
        void logLine(const std::string& level, const std::string& text, double now);

        // WarningSource.
        [[nodiscard]] nlohmann::json take(uint64_t connection) override;
        void forget(uint64_t connection) override;

    private:
        EventRing events_;
        EventRing lines_;
        std::mutex mutex_; // guards what follows
        RateLimiter limiter_;
        std::map<uint64_t, uint64_t> cursors_; // by connection: the number of the last line it has been told of
    };

} // Zoom
