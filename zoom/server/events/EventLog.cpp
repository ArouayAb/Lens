#include "zoom/server/events/EventLog.hpp"

#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        std::string cut(const std::string& text)
        {
            return text.size() <= EventLog::maxLineLength ? text : text.substr(0, EventLog::maxLineLength) + "...";
        }

    } // namespace

    void EventLog::logLine(const std::string& level, const std::string& text, double now)
    {
        const std::string line = cut(text);
        const uint64_t seq = lines_.append("log", {{"level", level}, {"text", line}});
        bool tell = false;
        uint64_t left = 0;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            tell = limiter_.allow(now);
            if (tell) left = limiter_.takeRefused();
        }
        if (!tell) return;
        Json data = {{"level", level}, {"text", line}, {"line", uint64Text(seq)}};
        if (left > 0) data["suppressed"] = left; // lines that did not become events since the last one that did: they are in the ring of lines
        events_.append("log", std::move(data));
    }

    Json EventLog::take(uint64_t connection)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        const uint64_t newest = lines_.newest();
        const auto found = cursors_.find(connection);
        if (found == cursors_.end()) {
            if (cursors_.size() >= maxCursors) cursors_.erase(cursors_.begin()); // a connection that never said goodbye: the oldest place goes
            cursors_[connection] = newest;
            return Json::array();
        }
        const EventRing::Page page = lines_.read(found->second, maxWarnings);
        Json warnings = Json::array();
        for (const Event& event : page.events) warnings.push_back({{"line", uint64Text(event.seq)}, {"level", event.data.value("level", std::string())}, {"text", event.data.value("text", std::string())}});
        found->second = page.next;
        return warnings;
    }

    void EventLog::forget(uint64_t connection)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        cursors_.erase(connection);
    }

} // Zoom
