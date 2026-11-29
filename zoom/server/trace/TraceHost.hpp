#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace Zoom {

    // What the trace methods need from an engine, and nothing more: the topics it can tell about, a way to turn them on, and the records of the frames it still remembers. The engine implements it (for Lens:
    // internal/engine/zoom/ZoomTraceAdapter.hpp, over the telemetry core); the tests implement it with a small fake. Called on the engine's thread, between two frames.

    // One topic as a client is told about it.
    struct TraceTopic {
        std::string name;   // "lights.kept"
        std::string kind;   // "span", "metric" or "record"
        std::string owner;
        std::string label;
        std::string unit;
        std::string level;  // the cheapest inspect mode that runs it ("Armed", "Watch", "Deep")
        std::string mode;   // what it is doing now ("Off", "Armed", "Watch", "Deep")
        uint64_t signals{0}; // the signals it has written since the start, and what they took in the engine's store: the work the topic costs, counted
        uint64_t bytes{0};
        bool pinned{false};  // somebody set its mode by hand (a client with trace.enable, or the engine's own setting): the engine's mode no longer decides it
    };

    // What to look for in the frames the engine remembers.
    struct TraceQuery {
        std::vector<std::string> topics;                 // empty: every topic
        std::optional<uint64_t> from;                    // the first frame; none: the oldest remembered
        std::optional<uint64_t> to;                      // the last frame; none: the newest
        std::optional<uint64_t> subject;                 // only the records about this thing (an entity)
        std::vector<std::string> changes;                // only these changes of a record ("entered", "left", "changed", "snapshot"); empty: all
        size_t limit{200};                               // at most this many records come back
    };

    struct TraceAnswer {
        std::optional<uint64_t> firstFrame;              // the oldest frame the engine remembers (none when it remembers none)
        std::optional<uint64_t> lastFrame;               // the newest
        std::vector<nlohmann::json> records;             // {frame (text), topic, data}, in the order of the frames
        bool truncated{false};                           // more than `limit` records matched
    };

    class TraceHost {
    public:
        virtual ~TraceHost() = default;
        [[nodiscard]] virtual std::vector<TraceTopic> topics() const = 0;
        // Turns topics on in `mode` ("Armed", "Watch" or "Deep"), off ("Off") or back to what the engine's own mode decides ("Auto"); an empty mode means the level of each topic. Returns the names that are not topics (nothing is done for them).
        virtual std::vector<std::string> enable(const std::vector<std::string>& names, const std::string& mode) = 0;
        // Gives back topics that a client turned on and has gone: each returns to what it was before the client (the engine's own mode, or the engine's own pin when it had one). Names that the client did not turn on are left as they are.
        virtual void release(const std::vector<std::string>& names) = 0;
        [[nodiscard]] virtual TraceAnswer query(const TraceQuery& query) const = 0;
    };

} // Zoom
