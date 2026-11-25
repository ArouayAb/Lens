#pragma once

#include <chrono>
#include "util/Log.hpp"

namespace Lens::Internal {

    // Measures time for the frame loop.
    class Clock {
    public:
        // Seconds since the previous tick (0 for the first one). Call once per frame.
        double tick()
        {
            LENS_LOG_BEGIN(trace, "Clock::tick");
            const auto now = std::chrono::steady_clock::now();
            const double delta = first_ ? 0.0 : std::chrono::duration<double>(now - last_).count();
            first_ = false;
            last_ = now;
            { LENS_LOG_END(trace, "Clock::tick", delta); return delta; }
        }

        // Seconds since the clock was created.
        [[nodiscard]] double elapsed() const
        {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
        }

    private:
        std::chrono::steady_clock::time_point start_{std::chrono::steady_clock::now()};
        std::chrono::steady_clock::time_point last_{start_};
        bool first_{true};
    };

} // Lens::Internal
