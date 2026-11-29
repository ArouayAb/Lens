// Tests of compareImages (the compare shared by assert.image and the tests of the engine) and of the names a golden may have.
#include <doctest/doctest.h>

#include "zoom/server/analyze/ImageCompare.hpp"

using namespace Zoom;

namespace {

    Image flat(uint32_t width, uint32_t height, uint8_t grey)
    {
        Image image;
        image.width = width;
        image.height = height;
        for (uint32_t i = 0; i < width * height; ++i) image.rgba.insert(image.rgba.end(), {grey, grey, grey, 255});
        return image;
    }

    void setPixel(Image& image, uint32_t x, uint32_t y, uint8_t grey)
    {
        const size_t at = (static_cast<size_t>(y) * image.width + x) * 4;
        image.rgba[at] = image.rgba[at + 1] = image.rgba[at + 2] = grey;
    }

} // namespace

TEST_CASE("two equal pictures are the same, with no pixel that differs and no heat")
{
    const Image a = flat(8, 4, 90);
    const CompareResult result = compareImages(a, a, {}, true);
    CHECK(result.same);
    CHECK(result.sizeMatches);
    CHECK(result.differing == 0);
    CHECK(result.maxDelta == 0);
    CHECK(result.pixelCount == 32);
    CHECK(result.heatmap.width == 8);
    for (size_t pixel = 0; pixel < 32; ++pixel) CHECK(result.heatmap.rgba[pixel * 4] == 90 / 4); // a dark copy of the picture
}

TEST_CASE("a pixel that moved is found, counted and red in the heatmap, where the others stay grey")
{
    const Image golden = flat(8, 4, 100);
    Image actual = golden;
    setPixel(actual, 5, 2, 220);
    const CompareResult result = compareImages(actual, golden, {}, true);
    CHECK_FALSE(result.same);
    CHECK(result.differing == 1);
    CHECK(result.maxDelta == 120);
    const size_t hot = (2 * 8 + 5) * 4;
    CHECK(result.heatmap.rgba[hot] == 255); // a big difference is full red
    CHECK(result.heatmap.rgba[hot + 1] == 0);
    CHECK(result.heatmap.rgba[hot + 2] == 0);
    CHECK(result.heatmap.rgba[0] == 100 / 4);
    CHECK(result.heatmap.rgba[3] == 255);
}

TEST_CASE("the tolerance is per channel and per count of pixels, and both must hold")
{
    const Image golden = flat(4, 4, 100);
    Image actual = golden;
    setPixel(actual, 0, 0, 103);
    setPixel(actual, 1, 0, 103);
    setPixel(actual, 2, 0, 120);
    CHECK_FALSE(compareImages(actual, golden, {0, 0}, false).same);
    CHECK_FALSE(compareImages(actual, golden, {3, 0}, false).same); // one pixel is further than 3
    CHECK(compareImages(actual, golden, {3, 1}, false).same);       // and one is allowed to
    CHECK(compareImages(actual, golden, {20, 0}, false).same);
    const CompareResult counted = compareImages(actual, golden, {2, 5}, false);
    CHECK(counted.differing == 3);
    CHECK(counted.same);
    CHECK(counted.heatmap.rgba.empty()); // none asked for
}

TEST_CASE("a difference in the alpha channel counts too")
{
    const Image golden = flat(2, 2, 10);
    Image actual = golden;
    actual.rgba[3] = 100;
    CHECK(compareImages(actual, golden, {}, false).differing == 1);
}

TEST_CASE("pictures of different sizes are never the same, and have no heatmap to show")
{
    const CompareResult result = compareImages(flat(4, 4, 1), flat(4, 5, 1), {255, 1000}, true);
    CHECK_FALSE(result.same);
    CHECK_FALSE(result.sizeMatches);
    CHECK(result.differing == 20);
    CHECK(result.heatmap.rgba.empty());
}

TEST_CASE("a picture whose bytes are not the size it says is not the same")
{
    Image broken = flat(4, 4, 1);
    broken.rgba.pop_back();
    CHECK_FALSE(compareImages(broken, flat(4, 4, 1), {255, 1000}, false).same);
    CHECK_FALSE(compareImages(flat(4, 4, 1), broken, {255, 1000}, false).same);
}

TEST_CASE("a golden name is letters, digits, dash, underscore and dot, and cannot leave its folder")
{
    for (const char* good : {"lights-on", "a", "Level_1.final", "7up", "x.y.z"}) CHECK(isGoldenName(good));
    for (const char* bad : {"", ".hidden", "-dash", "_under", "../up", "a/b", "a\\b", "a..b", "..", "with space", "tab\t", "new\nline", "ünï"}) {
        CAPTURE(bad);
        CHECK_FALSE(isGoldenName(bad));
    }
    CHECK(isGoldenName(std::string(maxGoldenNameLength, 'a')));
    CHECK_FALSE(isGoldenName(std::string(maxGoldenNameLength + 1, 'a')));
    CHECK_FALSE(isGoldenName(std::string_view("a\0b", 3)));
}
