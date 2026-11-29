#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace Zoom {

    // One thing that happened: a number that is never used twice in the session, a kind ("state", "hitch", "log", "progress"...) and what it says.
    struct Event {
        uint64_t seq{0};
        std::string kind;
        nlohmann::json data = nlohmann::json::object();
    };

    // The events a client can read after the fact: a ring with a cap in bytes and in number, that overwrites the oldest. The numbers (`seq`) come from one counter and are never reused, so a client that reads
    // with the last number it saw gets exactly what is new; if what it missed was overwritten, the answer says so (`lost`). Safe to use from any thread: a log line is made on whatever thread writes it.
    class EventRing {
    public:
        // `maxBytes` is what the events may take together (as the text of their data), `maxEvents` how many are kept; an event whose data alone is over maxEventBytes is kept without its data.
        EventRing(size_t maxBytes, size_t maxEvents);

        static constexpr size_t maxEventBytes = 8 * 1024;

        // The next number, for something that is sent to clients but not kept (the trace events: what they say is in the trace store).
        [[nodiscard]] uint64_t reserve();
        // Keeps an event and returns its number.
        uint64_t append(const std::string& kind, nlohmann::json data);

        struct Page {
            std::vector<Event> events;   // the events after `since`, oldest first, at most `max`
            uint64_t next{0};            // what to read with next time: the number of the last event given (or `since` when there was none)
            uint64_t first{0};           // the number of the oldest event still kept (0 when there is none)
            bool lost{false};            // events after `since` were overwritten before they were read (exact: a number that was only reserved is not a loss)
        };
        // The events with a number above `since` (0: from the oldest kept).
        [[nodiscard]] Page read(uint64_t since, size_t max) const;

        // The number of the last event kept (0 when none). Lock-free: the engine asks it at every inspection point, and an idle one must cost an atomic read.
        [[nodiscard]] uint64_t newest() const { return newest_.load(std::memory_order_acquire); }
        [[nodiscard]] size_t bytes() const;
        [[nodiscard]] size_t count() const;

    private:
        struct Stored {
            Event event;
            size_t bytes;
        };

        size_t maxBytes_;
        size_t maxEvents_;
        mutable std::mutex mutex_;
        std::deque<Stored> events_;
        size_t bytes_{0};
        uint64_t counter_{0};
        uint64_t evictedThrough_{0};            // the number of the newest event that was overwritten (0: none yet)
        std::atomic<uint64_t> newest_{0};
    };

} // Zoom
