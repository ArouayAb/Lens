#pragma once

#include "engine/telemetry/Telemetry.hpp"

namespace Lens::Internal {

    // The telemetry core measuring itself, as metrics (owner `telemetry`, always on): how many signals the frame that is ending wrote, what they took in the store, and how much of the store's ring is full. These are the
    // work counts of the overhead method (#167 (overhead method)): the work is counted exactly, and does not depend on the state of the machine as a time does.
    //   telemetry.signals    signals written in the frame so far
    //   telemetry.bytes      the same in bytes (a signal is a fixed size)
    //   telemetry.ringUsed   the share of the ring that holds a signal, in percent
    class TelemetryMeter {
    public:
        // Makes the three topics in `core` (throws std::invalid_argument if the names are taken).
        explicit TelemetryMeter(Telemetry& core);

        // Call inside the core's frame, as late as is useful (the three metrics are written now, and are not counted in what they say).
        void emit();

    private:
        Telemetry& core_;
        Topic* signals_{nullptr};
        Topic* bytes_{nullptr};
        Topic* ringUsed_{nullptr};
    };

} // Lens::Internal
