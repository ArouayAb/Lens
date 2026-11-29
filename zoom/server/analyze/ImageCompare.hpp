#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include "zoom/server/capture/Image.hpp"

namespace Zoom {

    // How much two pictures may differ and still count as the same: a pixel differs when one of its channels is more than `channel` (0 to 255) away from the other picture's, and the pictures are the same when no more than
    // `pixels` of their pixels differ.
    struct Tolerance {
        uint32_t channel{0};
        size_t pixels{0};
    };

    struct CompareResult {
        bool same{false};
        bool sizeMatches{true};   // pictures of different sizes are never the same, and there is nothing to compare pixel by pixel
        size_t pixelCount{0};     // of the golden
        size_t differing{0};      // the pixels that differ by more than the tolerance's channel
        uint32_t maxDelta{0};     // the largest difference of one channel in the picture
        Image heatmap;            // as big as the pictures, when asked for and when they have the same size: grey where they are the same, red (the brighter, the bigger the difference) where they differ
    };

    // Compares a picture with a golden one. Pure: the methods of the inspection server and the tests of the engine use this one function.
    [[nodiscard]] CompareResult compareImages(const Image& actual, const Image& golden, const Tolerance& tolerance, bool withHeatmap);

    // Whether `name` may name a golden picture: letters, digits, '-', '_' and '.', starting with a letter or a digit, at most maxGoldenNameLength long, with no way to leave the folder of goldens.
    inline constexpr size_t maxGoldenNameLength = 64;
    [[nodiscard]] bool isGoldenName(std::string_view name) noexcept;

} // Zoom
