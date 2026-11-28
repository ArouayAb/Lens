#include "engine/profiling/HitchDetector.hpp"

#include <algorithm>

namespace Lens::Internal {

    double HitchDetector::median() const
    {
        std::array<double, windowSize> sorted = window_;
        const auto middle = sorted.begin() + static_cast<std::ptrdiff_t>(count_ / 2);
        std::nth_element(sorted.begin(), middle, sorted.begin() + static_cast<std::ptrdiff_t>(count_));
        return *middle;
    }

    bool HitchDetector::check(double milliseconds)
    {
        bool hitch = false;
        if (fixedMs_ > 0.0) {
            lastThresholdMs_ = fixedMs_;
            hitch = milliseconds > fixedMs_;
        } else if (count_ >= warmupFrames) {
            lastThresholdMs_ = std::max(median() * automaticFactor, minimumAutomaticMs);
            hitch = milliseconds > lastThresholdMs_;
        } else {
            lastThresholdMs_ = 0.0;
        }

        window_[next_] = milliseconds;
        next_ = (next_ + 1) % windowSize;
        count_ = std::min(count_ + 1, windowSize);
        return hitch;
    }

} // Lens::Internal
