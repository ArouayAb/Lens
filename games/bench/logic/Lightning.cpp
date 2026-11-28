#include "Lightning.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include "Scatter.hpp"

namespace Bench {

    namespace {
        constexpr double windowSeconds = 5.0;
        constexpr double echo = 0.25; // the second flash, after the first
    }

    float lightningFlash(double time, unsigned seed)
    {
        if (time < 0.0) return 0.0f;
        const auto window = static_cast<long long>(std::floor(time / windowSeconds));
        double flash = 0.0;
        // The strike of this window, and the end of the one before (its flashes may reach into this window).
        for (long long w = std::max<long long>(window - 1, 0); w <= window; ++w) {
            std::mt19937 random(static_cast<unsigned>(w) * 7919u + seed * 104729u + 17u);
            const double start = static_cast<double>(w) * windowSeconds + static_cast<double>(randomBetween(random, 0.3f, 3.8f));
            const double strength = static_cast<double>(randomBetween(random, 0.7f, 1.0f));
            const double t = time - start;
            if (t < 0.0) continue;
            flash = std::max(flash, strength * std::exp(-t * 14.0));
            if (t >= echo) flash = std::max(flash, 0.6 * strength * std::exp(-(t - echo) * 12.0));
        }
        return static_cast<float>(std::clamp(flash, 0.0, 1.0));
    }

} // Bench
