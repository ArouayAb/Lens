#pragma once

#include <cstdint>

namespace Zoom {

    // Lets a flood through as a trickle: a bucket that holds `burst` things and gets `perSecond` more each second. What is refused is counted, so that the next thing that goes through can say how many
    // were left out. Time is given by the caller (in seconds from any fixed start), so that a test makes it go as it wants. Not safe to use from two threads at once: the user holds its own lock.
    class RateLimiter {
    public:
        RateLimiter(double perSecond, double burst) : perSecond_(perSecond), burst_(burst), tokens_(burst) {}

        // Whether one more thing may go through at `now`.
        [[nodiscard]] bool allow(double now);
        // How many were refused since this was last asked, and forgets them.
        [[nodiscard]] uint64_t takeRefused();

    private:
        double perSecond_;
        double burst_;
        double tokens_;
        double last_{0.0};
        bool started_{false};
        uint64_t refused_{0};
    };

} // Zoom
