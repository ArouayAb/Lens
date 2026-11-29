#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "zoom/server/trace/TraceHost.hpp"

namespace Zoom {

    // Which topics each client turned on with `trace.enable`, so that when a client goes away without turning them off, they go back to the engine's own choice at the next frame and do not run, at their cost, for nobody.
    class TracePins {
    public:
        // `connection` chose a mode for these topics (a mode of Auto gives them back at once, and they are no longer its to release).
        void chose(uint64_t connection, const std::vector<std::string>& names, bool autoMode);

        // On the engine's thread, at the start of a frame: gives back the topics of every connection that is not connected any more.
        void releaseGone(TraceHost& host, const std::function<bool(uint64_t connection)>& connected);

        [[nodiscard]] size_t count() const;

    private:
        std::map<uint64_t, std::set<std::string>> byConnection_;
    };

} // Zoom
