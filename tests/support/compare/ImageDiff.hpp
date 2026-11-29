#pragma once

// Compares two pictures with a tolerance, for the end-to-end tests. Different GPUs and drivers may differ by a little, which is why there is one.

#include <lens/core/Geometry.hpp>
#include <algorithm>
#include <cstdlib>

namespace LensTest {

    struct ImageDifference {
        bool sameSize{true};
        double mean{0.0};         // the mean difference per colour channel, 0 to 255
        double outlierShare{0.0}; // the share of pixels (0 to 1) where some channel differs by more than the outlier level
    };

    struct ImageTolerance {
        double mean{2.0};
        double outlierShare{0.02};
    };

    // How far apart two RGBA pictures are (alpha is not compared). `outlierLevel`: how much one channel may differ before the pixel is counted as an outlier.
    [[nodiscard]] inline ImageDifference compareImages(const Lens::ImageData& actual, const Lens::ImageData& expected, int outlierLevel = 24)
    {
        ImageDifference difference;
        if (actual.width != expected.width || actual.height != expected.height || actual.pixels.size() != expected.pixels.size()) {
            difference.sameSize = false;
            return difference;
        }
        const size_t pixels = static_cast<size_t>(actual.width) * actual.height;
        if (pixels == 0) return difference;
        double total = 0.0;
        size_t outliers = 0;
        for (size_t i = 0; i < pixels; ++i) {
            int worst = 0;
            for (size_t channel = 0; channel < 3; ++channel) {
                const int a = actual.pixels[i * 4 + channel];
                const int b = expected.pixels[i * 4 + channel];
                const int gap = std::abs(a - b);
                total += gap;
                worst = std::max(worst, gap);
            }
            if (worst > outlierLevel) ++outliers;
        }
        difference.mean = total / (static_cast<double>(pixels) * 3.0);
        difference.outlierShare = static_cast<double>(outliers) / static_cast<double>(pixels);
        return difference;
    }

    // A picture of where two pictures differ, for a person or an agent to look at when a golden test fails: red where some channel is more than `outlierLevel` apart (the brighter, the further apart), and a dark copy of the
    // actual picture elsewhere. Empty when the sizes differ. (The inspection server has the same picture in zoom/server/analyze/ImageCompare.cpp; the tests of a release build have no server to take it from.)
    [[nodiscard]] inline Lens::ImageData differenceHeatmap(const Lens::ImageData& actual, const Lens::ImageData& expected, int outlierLevel = 24)
    {
        Lens::ImageData heat;
        if (actual.width != expected.width || actual.height != expected.height || actual.pixels.size() != expected.pixels.size()) return heat;
        constexpr int redBase = 64;   // a pixel over the level is never darker than this red
        constexpr int heatBoost = 4;  // and 64 levels further apart is full red
        constexpr int dimming = 4;    // the pixels that are close show the picture, dark
        heat.width = actual.width;
        heat.height = actual.height;
        heat.pixels.resize(actual.pixels.size());
        for (size_t i = 0; i < static_cast<size_t>(actual.width) * actual.height; ++i) {
            int worst = 0;
            for (size_t channel = 0; channel < 3; ++channel) worst = std::max(worst, std::abs(actual.pixels[i * 4 + channel] - expected.pixels[i * 4 + channel]));
            for (size_t channel = 0; channel < 3; ++channel) heat.pixels[i * 4 + channel] = worst > outlierLevel ? static_cast<uint8_t>(channel == 0 ? std::min(255, redBase + worst * heatBoost) : 0) : static_cast<uint8_t>(actual.pixels[i * 4 + channel] / dimming);
            heat.pixels[i * 4 + 3] = 255;
        }
        return heat;
    }

    [[nodiscard]] inline bool isCloseEnough(const ImageDifference& difference, const ImageTolerance& tolerance = {})
    {
        return difference.sameSize && difference.mean <= tolerance.mean && difference.outlierShare <= tolerance.outlierShare;
    }

} // namespace LensTest
