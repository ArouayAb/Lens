#pragma once

#include <cstdint>

namespace Collector {

    // A small deterministic random number generator (xorshift32). The same seed always gives the same sequence, on
    // every machine, which is what makes levels reproducible and tests stable. (std::mt19937 would also be
    // deterministic, but the standard distributions are not, so ranges are computed by hand here.)
    class Random {
    public:
        explicit Random(uint32_t seed) : state_(seed != 0 ? seed : 0x9E3779B9u) {}

        [[nodiscard]] uint32_t next()
        {
            state_ ^= state_ << 13;
            state_ ^= state_ >> 17;
            state_ ^= state_ << 5;
            return state_;
        }

        // A number in [0, 1).
        [[nodiscard]] float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }

        // A number in [low, high).
        [[nodiscard]] float range(float low, float high) { return low + (high - low) * unit(); }

    private:
        uint32_t state_;
    };

} // Collector
