#pragma once

#include "engine/telemetry/Telemetry.hpp"
#include "zoom/server/trace/TraceHost.hpp"

namespace Lens::Internal {

    // What the trace methods of the inspection server ask of the engine: the topics of the telemetry core, turning them on, and the records of the frames its store still holds (the oldest are gone: it is a ring
    // with a byte cap). Built only with LENS_INSPECT, like the other Zoom adapters. It reads the finished frames only, on the engine's thread at the start of a frame, so a frame is never half read.
    //
    // A record is told as {frame, topic, data}, `data` being, by the kind of the topic:
    //   record: {change, subject, values[4]}      (change: entered, left, changed or snapshot)
    //   metric: {value}
    //   span:   {startMs, durationMs, depth, detail}
    class ZoomTraceAdapter final : public Zoom::TraceHost {
    public:
        explicit ZoomTraceAdapter(Telemetry& core) : core_(core) {}

        [[nodiscard]] std::vector<Zoom::TraceTopic> topics() const override;
        std::vector<std::string> enable(const std::vector<std::string>& names, const std::string& mode) override;
        [[nodiscard]] Zoom::TraceAnswer query(const Zoom::TraceQuery& query) const override;

    private:
        Telemetry& core_;
    };

} // Lens::Internal
