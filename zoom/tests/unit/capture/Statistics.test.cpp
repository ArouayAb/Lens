// Tests of the measurements: the sRGB decoding, the value of a pixel for a channel and a space, and the statistics of a region (mean, minimum, maximum, median, 99th percentile) on pictures whose answer is known.
#include <doctest/doctest.h>

#include <cmath>
#include "zoom/server/capture/Statistics.hpp"

using namespace Zoom;

namespace {
    Image filled(uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b)
    {
        Image image;
        image.width = width;
        image.height = height;
        for (uint32_t i = 0; i < width * height; ++i) image.rgba.insert(image.rgba.end(), {r, g, b, 255});
        return image;
    }

    // A picture of one row where pixel x is grey x (so 0 to 255).
    Image ramp()
    {
        Image image;
        image.width = 256;
        image.height = 1;
        for (uint32_t x = 0; x < 256; ++x) image.rgba.insert(image.rgba.end(), {static_cast<uint8_t>(x), static_cast<uint8_t>(x), static_cast<uint8_t>(x), 255});
        return image;
    }
}

TEST_CASE("the sRGB decoding gives 0 for black, 1 for white, and the standard value in between")
{
    CHECK(srgbToLinear(0) == 0.0);
    CHECK(srgbToLinear(255) == doctest::Approx(1.0));
    CHECK(srgbToLinear(128) == doctest::Approx(0.2158605).epsilon(1e-5)); // the usual mid grey: 128 encoded is about 21.6% of the light
    CHECK(srgbToLinear(10) == doctest::Approx(10.0 / 255.0 / 12.92).epsilon(1e-9)); // the straight part near black
    for (int i = 1; i < 256; ++i) CHECK(srgbToLinear(static_cast<uint8_t>(i)) > srgbToLinear(static_cast<uint8_t>(i - 1))); // always rising
}

TEST_CASE("a pixel's value is one channel, or the brightness with the weights of Rec. 709, as encoded or as light")
{
    const std::array<uint8_t, 4> pixel{255, 128, 0, 255};
    CHECK(valueOf(pixel, Channel::Red, Space::Srgb) == doctest::Approx(1.0));
    CHECK(valueOf(pixel, Channel::Green, Space::Srgb) == doctest::Approx(128.0 / 255.0));
    CHECK(valueOf(pixel, Channel::Blue, Space::Srgb) == 0.0);
    CHECK(valueOf(pixel, Channel::Green, Space::Linear) == doctest::Approx(srgbToLinear(128)));
    CHECK(valueOf(pixel, Channel::Luma, Space::Srgb) == doctest::Approx(0.2126 * 1.0 + 0.7152 * 128.0 / 255.0));
    CHECK(valueOf(pixel, Channel::Luma, Space::Linear) == doctest::Approx(0.2126 + 0.7152 * srgbToLinear(128)));
    CHECK(valueOf({255, 255, 255, 0}, Channel::Luma, Space::Srgb) == doctest::Approx(1.0)); // alpha is not light
}

TEST_CASE("a flat region has one value: all the statistics are it")
{
    const RegionStats stats = measureRegion(filled(8, 4, 64, 64, 64), {0, 0, 8, 4}, Channel::Luma, Space::Srgb);
    CHECK(stats.count == 32);
    for (const double value : {stats.mean, stats.minimum, stats.maximum, stats.p50, stats.p99}) CHECK(value == doctest::Approx(64.0 / 255.0).epsilon(1e-6));
}

TEST_CASE("the statistics of a ramp from black to white are known: mean, extremes, median and the 99th percentile by nearest rank")
{
    const RegionStats stats = measureRegion(ramp(), {0, 0, 256, 1}, Channel::Red, Space::Srgb);
    CHECK(stats.count == 256);
    CHECK(stats.minimum == 0.0);
    CHECK(stats.maximum == doctest::Approx(1.0));
    CHECK(stats.mean == doctest::Approx(127.5 / 255.0)); // the mean of 0..255
    CHECK(stats.p50 == doctest::Approx(127.0 / 255.0));  // rank ceil(0.5 * 256) = 128, the value 127
    CHECK(stats.p99 == doctest::Approx(253.0 / 255.0));  // rank ceil(0.99 * 256) = 254, the value 253
}

TEST_CASE("only the pixels of the region are measured")
{
    Image image = filled(8, 8, 0, 0, 0);
    for (uint32_t y = 2; y < 4; ++y) {
        for (uint32_t x = 2; x < 6; ++x) {
            uint8_t* p = image.rgba.data() + (static_cast<size_t>(y) * 8 + x) * 4;
            p[0] = p[1] = p[2] = 200;
        }
    }
    const RegionStats inside = measureRegion(image, {2, 2, 4, 2}, Channel::Green, Space::Srgb);
    CHECK(inside.count == 8);
    CHECK(inside.minimum == doctest::Approx(200.0 / 255.0));
    CHECK(inside.maximum == doctest::Approx(200.0 / 255.0));
    const RegionStats around = measureRegion(image, {0, 0, 8, 8}, Channel::Green, Space::Srgb);
    CHECK(around.count == 64);
    CHECK(around.mean == doctest::Approx(8.0 * 200.0 / 255.0 / 64.0));
}

TEST_CASE("linear and encoded measurements of the same region differ the way light and encoding do")
{
    const Image grey = filled(4, 4, 128, 128, 128);
    const double encoded = measureRegion(grey, {0, 0, 4, 4}, Channel::Luma, Space::Srgb).mean;
    const double light = measureRegion(grey, {0, 0, 4, 4}, Channel::Luma, Space::Linear).mean;
    CHECK(encoded == doctest::Approx(128.0 / 255.0));
    CHECK(light == doctest::Approx(srgbToLinear(128)));
    CHECK(light < encoded);
}

TEST_CASE("a region outside the picture is refused")
{
    CHECK_THROWS_AS(static_cast<void>(measureRegion(filled(4, 4, 0, 0, 0), {2, 2, 4, 4}, Channel::Luma, Space::Linear)), std::invalid_argument);
}
