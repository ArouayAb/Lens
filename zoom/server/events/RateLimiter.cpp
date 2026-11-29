#include "zoom/server/events/RateLimiter.hpp"

#include <algorithm>

namespace Zoom {

    bool RateLimiter::allow(double now)
    {
        if (started_ && now > last_) tokens_ = std::min(burst_, tokens_ + (now - last_) * perSecond_);
        started_ = true;
        last_ = std::max(last_, now); // a clock that steps back refills nothing
        if (tokens_ >= 1.0) {
            tokens_ -= 1.0;
            return true;
        }
        ++refused_;
        return false;
    }

    uint64_t RateLimiter::takeRefused()
    {
        const uint64_t count = refused_;
        refused_ = 0;
        return count;
    }

} // Zoom
