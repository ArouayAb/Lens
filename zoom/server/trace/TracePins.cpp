#include "zoom/server/trace/TracePins.hpp"

namespace Zoom {

    void TracePins::chose(uint64_t connection, const std::vector<std::string>& names, bool autoMode)
    {
        std::set<std::string>& mine = byConnection_[connection];
        for (const std::string& name : names) {
            if (autoMode) mine.erase(name);
            else mine.insert(name);
        }
        if (mine.empty()) byConnection_.erase(connection);
    }

    void TracePins::releaseGone(TraceHost& host, const std::function<bool(uint64_t)>& connected)
    {
        for (auto it = byConnection_.begin(); it != byConnection_.end();) {
            if (connected(it->first)) {
                ++it;
                continue;
            }
            host.release(std::vector<std::string>(it->second.begin(), it->second.end()));
            it = byConnection_.erase(it);
        }
    }

    size_t TracePins::count() const
    {
        size_t total = 0;
        for (const auto& entry : byConnection_) total += entry.second.size();
        return total;
    }

} // Zoom
