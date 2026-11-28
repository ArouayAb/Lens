#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace Zoom {

    // A picture and a part of it, as the capture and measure methods use them. The pixels are 8 bits a channel, red green blue alpha, row by row from the top, encoded as sRGB (what a screen shows).
    struct Rect {
        uint32_t x{0};
        uint32_t y{0};
        uint32_t width{0};
        uint32_t height{0};
    };

    // How big a picture is.
    struct Size {
        uint32_t width{0};
        uint32_t height{0};
    };

    struct Image {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> rgba;
    };

    // Whether the rectangle has a size and lies entirely inside the picture.
    [[nodiscard]] bool contains(const Image& image, const Rect& rect) noexcept;

    // The part of the picture in the rectangle, as a picture of its own. Throws std::invalid_argument, saying what is outside, when the rectangle is not inside the picture.
    [[nodiscard]] Image crop(const Image& image, const Rect& rect);

    // The four channels of one pixel (x and y must be inside the picture).
    [[nodiscard]] std::array<uint8_t, 4> pixelAt(const Image& image, uint32_t x, uint32_t y) noexcept;

} // Zoom
