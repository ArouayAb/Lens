// Tests of the picture helpers: what lies inside a picture, cutting a part out of it, and reading a pixel.
#include <doctest/doctest.h>

#include <limits>
#include "zoom/server/capture/Image.hpp"

using namespace Zoom;

namespace {
    // A picture where the pixel at (x, y) is (x, y, x + y, 255), so every pixel says where it is.
    Image numbered(uint32_t width, uint32_t height)
    {
        Image image;
        image.width = width;
        image.height = height;
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                image.rgba.insert(image.rgba.end(), {static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(x + y), 255});
            }
        }
        return image;
    }
}

TEST_CASE("a rectangle is inside a picture when it has a size and fits entirely")
{
    const Image image = numbered(10, 6);
    CHECK(contains(image, {0, 0, 10, 6}));
    CHECK(contains(image, {9, 5, 1, 1}));
    CHECK_FALSE(contains(image, {0, 0, 0, 5}));  // no width
    CHECK_FALSE(contains(image, {0, 0, 5, 0}));  // no height
    CHECK_FALSE(contains(image, {10, 0, 1, 1})); // starts outside
    CHECK_FALSE(contains(image, {0, 6, 1, 1}));
    CHECK_FALSE(contains(image, {5, 0, 6, 1}));  // runs past the right edge
    CHECK_FALSE(contains(image, {0, 5, 1, 2}));  // runs past the bottom
    CHECK_FALSE(contains(image, {4, 0, std::numeric_limits<uint32_t>::max(), 1})); // an overflow must not make it fit
}

TEST_CASE("a part cut out of a picture is the same pixels, row by row")
{
    const Image image = numbered(10, 6);
    const Image part = crop(image, {3, 2, 4, 3});
    REQUIRE(part.width == 4);
    REQUIRE(part.height == 3);
    REQUIRE(part.rgba.size() == 4 * 3 * 4);
    for (uint32_t y = 0; y < 3; ++y) {
        for (uint32_t x = 0; x < 4; ++x) CHECK(pixelAt(part, x, y) == pixelAt(image, x + 3, y + 2));
    }
    CHECK(crop(image, {0, 0, 10, 6}).rgba == image.rgba); // the whole picture is itself
}

TEST_CASE("cutting outside the picture is an error that says what and where")
{
    const Image image = numbered(10, 6);
    CHECK_THROWS_WITH_AS(static_cast<void>(crop(image, {8, 4, 5, 5})), doctest::Contains("x 8, y 4, 5 by 5"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(crop(image, {0, 0, 0, 0})), doctest::Contains("10 by 6"), std::invalid_argument);
}

TEST_CASE("a pixel is read as red, green, blue and alpha")
{
    const Image image = numbered(10, 6);
    CHECK(pixelAt(image, 7, 4) == std::array<uint8_t, 4>{7, 4, 11, 255});
    CHECK(pixelAt(image, 0, 0) == std::array<uint8_t, 4>{0, 0, 0, 255});
}
