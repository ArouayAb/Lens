#pragma once

#include <cstdint>
#include "zoom/server/capture/Image.hpp"

namespace Zoom {

    // What to measure of each pixel: its brightness (luma, with the weights of Rec. 709) or one channel. `Srgb` measures the values as they are in the picture (0 to 1 as encoded, what a screen shows); `Linear`
    // first turns them into the light they stand for, which is what to compare when a number about the brightness of the scene is wanted.
    enum class Channel { Luma, Red, Green, Blue };
    enum class Space { Linear, Srgb };

    struct RegionStats {
        uint64_t count{0}; // pixels measured
        double mean{0.0};
        double minimum{0.0};
        double maximum{0.0};
        double p50{0.0};   // the median (nearest rank)
        double p99{0.0};
    };

    // The sRGB encoding of 8 bits to light, 0 to 1.
    [[nodiscard]] double srgbToLinear(uint8_t encoded) noexcept;

    // The value of one pixel (0 to 1) for a channel and a space.
    [[nodiscard]] double valueOf(const std::array<uint8_t, 4>& pixel, Channel channel, Space space) noexcept;

    // The statistics of a region of a picture. The region must be inside it (see contains).
    [[nodiscard]] RegionStats measureRegion(const Image& image, const Rect& rect, Channel channel, Space space);

} // Zoom
