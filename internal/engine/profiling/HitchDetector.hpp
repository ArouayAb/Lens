#pragma once

#include <array>
#include <cstddef>

namespace Lens::Internal {

    // Decides whether a frame was a hitch: much slower than the frames around it. It is given the time of every frame, in milliseconds.
    //
    // With a fixed threshold, a frame is a hitch when it is longer than that. Without one (0), the threshold follows the game: twice the median of the last
    // frames (the median, so that a few hitches do not raise what is normal), and never less than minimumAutomaticMs, because a frame of 3 ms that takes 6 is
    // not something to look into. No hitch is found before warmupFrames frames have been seen (the first frames of a program are always slow).
    class HitchDetector {
    public:
        static constexpr size_t windowSize = 120;
        static constexpr size_t warmupFrames = 30;
        static constexpr double automaticFactor = 2.0;
        static constexpr double minimumAutomaticMs = 8.0;

        // 0 (or less) for the automatic threshold.
        void setThreshold(double milliseconds) { fixedMs_ = milliseconds > 0.0 ? milliseconds : 0.0; }

        // A frame took `milliseconds`. Returns whether it was a hitch. The frame joins the window afterwards, so it is compared with the frames before it.
        bool check(double milliseconds);

        // What the last checked frame was compared with (0 while there is no threshold yet).
        [[nodiscard]] double thresholdMs() const { return lastThresholdMs_; }

    private:
        [[nodiscard]] double median() const;

        double fixedMs_{0.0};
        double lastThresholdMs_{0.0};
        std::array<double, windowSize> window_{};
        size_t next_{0};
        size_t count_{0};
    };

} // Lens::Internal
