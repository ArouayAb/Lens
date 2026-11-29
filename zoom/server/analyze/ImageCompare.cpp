#include "zoom/server/analyze/ImageCompare.hpp"

#include <algorithm>
#include <cctype>

namespace Zoom {

    namespace {

        constexpr size_t channelCount = 4;
        constexpr uint32_t heatBoost = 4;       // a difference of 64 or more is full red
        constexpr uint32_t sameDimming = 4;     // the pixels that are the same show as a dark copy of the picture
        constexpr uint32_t channelMax = 255;
        constexpr uint32_t redBase = 64;        // a difference over the tolerance is never darker than this red

        uint32_t pixelDelta(const uint8_t* a, const uint8_t* b)
        {
            uint32_t largest = 0;
            for (size_t c = 0; c < channelCount; ++c) largest = std::max<uint32_t>(largest, a[c] > b[c] ? a[c] - b[c] : b[c] - a[c]);
            return largest;
        }

    } // namespace

    CompareResult compareImages(const Image& actual, const Image& golden, const Tolerance& tolerance, bool withHeatmap)
    {
        CompareResult result;
        result.pixelCount = static_cast<size_t>(golden.width) * golden.height;
        if (actual.width != golden.width || actual.height != golden.height || actual.rgba.size() != golden.rgba.size() || golden.rgba.size() != result.pixelCount * channelCount) {
            result.sizeMatches = false;
            result.differing = result.pixelCount;
            return result;
        }
        if (withHeatmap) {
            result.heatmap.width = golden.width;
            result.heatmap.height = golden.height;
            result.heatmap.rgba.resize(golden.rgba.size());
        }
        for (size_t pixel = 0; pixel < result.pixelCount; ++pixel) {
            const uint8_t* a = actual.rgba.data() + pixel * channelCount;
            const uint8_t* g = golden.rgba.data() + pixel * channelCount;
            const uint32_t delta = pixelDelta(a, g);
            result.maxDelta = std::max(result.maxDelta, delta);
            const bool differs = delta > tolerance.channel;
            if (differs) ++result.differing;
            if (withHeatmap) {
                uint8_t* out = result.heatmap.rgba.data() + pixel * channelCount;
                if (differs) {
                    out[0] = static_cast<uint8_t>(std::min(channelMax, redBase + delta * heatBoost));
                    out[1] = out[2] = 0;
                } else {
                    out[0] = static_cast<uint8_t>(a[0] / sameDimming);
                    out[1] = static_cast<uint8_t>(a[1] / sameDimming);
                    out[2] = static_cast<uint8_t>(a[2] / sameDimming);
                }
                out[3] = channelMax;
            }
        }
        result.same = result.differing <= tolerance.pixels;
        return result;
    }

    bool isGoldenName(std::string_view name) noexcept
    {
        if (name.empty() || name.size() > maxGoldenNameLength || !std::isalnum(static_cast<unsigned char>(name.front()))) return false;
        if (name.find("..") != std::string_view::npos) return false;
        return std::all_of(name.begin(), name.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.'; });
    }

} // Zoom
