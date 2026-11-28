#include "zoom/server/capture/Statistics.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace Zoom {

    namespace {

        // The sRGB decoding of every 8-bit value, made once.
        const std::array<double, 256>& decodeTable()
        {
            static const std::array<double, 256> table = [] {
                std::array<double, 256> values{};
                for (size_t i = 0; i < values.size(); ++i) {
                    const double c = static_cast<double>(i) / 255.0;
                    values[i] = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
                }
                return values;
            }();
            return table;
        }

        constexpr double lumaRed = 0.2126;
        constexpr double lumaGreen = 0.7152;
        constexpr double lumaBlue = 0.0722;

        // The value at a rank of the sorted values: nearest rank, ceil(p * n) as the position counted from one.
        double nearestRank(std::vector<float>& values, double p)
        {
            const size_t n = values.size();
            const size_t position = std::max<size_t>(1, static_cast<size_t>(std::ceil(p * static_cast<double>(n))));
            std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(position - 1), values.end());
            return static_cast<double>(values[position - 1]);
        }

    } // namespace

    double srgbToLinear(uint8_t encoded) noexcept
    {
        return decodeTable()[encoded];
    }

    double valueOf(const std::array<uint8_t, 4>& pixel, Channel channel, Space space) noexcept
    {
        const auto one = [space](uint8_t value) { return space == Space::Linear ? srgbToLinear(value) : static_cast<double>(value) / 255.0; };
        switch (channel) {
            case Channel::Red: return one(pixel[0]);
            case Channel::Green: return one(pixel[1]);
            case Channel::Blue: return one(pixel[2]);
            case Channel::Luma: return lumaRed * one(pixel[0]) + lumaGreen * one(pixel[1]) + lumaBlue * one(pixel[2]);
        }
        return 0.0;
    }

    RegionStats measureRegion(const Image& image, const Rect& rect, Channel channel, Space space)
    {
        if (!contains(image, rect)) throw std::invalid_argument("the region is not inside the picture");
        std::vector<float> values;
        values.reserve(static_cast<size_t>(rect.width) * rect.height);
        double sum = 0.0;
        for (uint32_t y = rect.y; y < rect.y + rect.height; ++y) {
            for (uint32_t x = rect.x; x < rect.x + rect.width; ++x) {
                const double value = valueOf(pixelAt(image, x, y), channel, space);
                sum += value;
                values.push_back(static_cast<float>(value));
            }
        }
        RegionStats stats;
        stats.count = values.size();
        stats.mean = sum / static_cast<double>(values.size());
        const auto [low, high] = std::minmax_element(values.begin(), values.end());
        stats.minimum = static_cast<double>(*low);
        stats.maximum = static_cast<double>(*high);
        stats.p50 = nearestRank(values, 0.50);
        stats.p99 = nearestRank(values, 0.99);
        return stats;
    }

} // Zoom
