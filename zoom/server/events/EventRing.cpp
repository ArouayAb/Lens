#include "zoom/server/events/EventRing.hpp"

#include <algorithm>

namespace Zoom {

    EventRing::EventRing(size_t maxBytes, size_t maxEvents) : maxBytes_(maxBytes), maxEvents_(std::max<size_t>(maxEvents, 1)) {}

    uint64_t EventRing::reserve()
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        return ++counter_;
    }

    uint64_t EventRing::append(const std::string& kind, nlohmann::json data)
    {
        std::string text = data.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        if (text.size() > maxEventBytes) { // too big for a ring of small things: the event is kept, its data is not
            data = {{"truncated", true}, {"bytes", text.size()}};
            text = data.dump();
        }
        const size_t size = kind.size() + text.size();
        const std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back({{++counter_, kind, std::move(data)}, size});
        bytes_ += size;
        while (events_.size() > 1 && (bytes_ > maxBytes_ || events_.size() > maxEvents_)) { // the oldest go; the newest always stays
            bytes_ -= events_.front().bytes;
            evictedThrough_ = events_.front().event.seq;
            events_.pop_front();
        }
        newest_.store(events_.back().event.seq, std::memory_order_release);
        return events_.back().event.seq;
    }

    EventRing::Page EventRing::read(uint64_t since, size_t max) const
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        Page page;
        page.next = since;
        if (events_.empty()) return page;
        page.first = events_.front().event.seq;
        page.lost = since != 0 && since < evictedThrough_; // an event after `since` was overwritten (a number that was only reserved never was an event)
        for (const Stored& stored : events_) {
            if (stored.event.seq <= since) continue;
            if (page.events.size() >= max) break;
            page.events.push_back(stored.event);
            page.next = stored.event.seq;
        }
        return page;
    }

    size_t EventRing::bytes() const
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        return bytes_;
    }

    size_t EventRing::count() const
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        return events_.size();
    }

} // Zoom
