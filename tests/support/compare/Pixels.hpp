#pragma once

// Reading pictures that tests draw: a pixel, how far two pixels are apart, and how many different colours a picture has.

#include <cstdint>
#include <cstdlib>
#include <set>
#include <vector>

namespace LensTest {

    struct Pixel {
        int r, g, b;
        friend bool operator==(const Pixel&, const Pixel&) = default;
    };

    inline Pixel pixelAt(const std::vector<uint8_t>& image, int width, int x, int y)
    {
        const size_t offset = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
        return {image[offset], image[offset + 1], image[offset + 2]};
    }

    // For the 64 by 64 pictures of the lighting and material tests.
    struct Rgb {
        int r, g, b;
    };

    inline Rgb pixelAt(const std::vector<uint8_t>& image, int x, int y)
    {
        const size_t offset = (static_cast<size_t>(y) * 64 + static_cast<size_t>(x)) * 4;
        return {image[offset], image[offset + 1], image[offset + 2]};
    }

    inline int distance(const Pixel& a, const Pixel& b)
    {
        return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
    }

    inline size_t distinctColors(const std::vector<uint8_t>& image)
    {
        std::set<uint32_t> colors;
        for (size_t i = 0; i + 3 < image.size(); i += 4) {
            colors.insert(static_cast<uint32_t>(image[i]) | static_cast<uint32_t>(image[i + 1]) << 8 | static_cast<uint32_t>(image[i + 2]) << 16);
        }
        return colors.size();
    }

} // namespace LensTest
