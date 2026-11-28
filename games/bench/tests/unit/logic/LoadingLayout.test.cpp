// Tests of the loading screen's layout: the bar fills as the work is done, and the whole is in the screen at any size.
#include <doctest/doctest.h>

#include "LoadingLayout.hpp"

using namespace Bench;

TEST_CASE("the fill is the share done of the inside of the frame: empty at 0, full at 1, half at a half")
{
    const LoadingLayout empty = loadingLayout(1280.0f, 720.0f, 0.0f);
    const LoadingLayout half = loadingLayout(1280.0f, 720.0f, 0.5f);
    const LoadingLayout full = loadingLayout(1280.0f, 720.0f, 1.0f);
    CHECK(empty.fill.width == 0.0f);
    CHECK(half.fill.width == doctest::Approx(full.fill.width * 0.5f));
    CHECK(full.fill.width < full.bar.width); // inside the frame
    CHECK(full.fill.x > full.bar.x);
    CHECK(full.fill.x + full.fill.width < full.bar.x + full.bar.width);
}

TEST_CASE("a fraction outside 0 to 1 is brought into it")
{
    CHECK(loadingLayout(1280.0f, 720.0f, -3.0f).fill.width == 0.0f);
    CHECK(loadingLayout(1280.0f, 720.0f, 7.0f).fill.width == doctest::Approx(loadingLayout(1280.0f, 720.0f, 1.0f).fill.width));
}

TEST_CASE("the bar is centred, the lines of text go down the screen in order, and everything is on the screen at the sizes of the four resolutions")
{
    for (const float width : {1280.0f, 1920.0f, 2560.0f, 3840.0f, 1000.0f, 640.0f}) {
        const float height = width * 9.0f / 16.0f;
        const LoadingLayout layout = loadingLayout(width, height, 0.4f);
        INFO(width);
        CHECK(layout.bar.x + layout.bar.width * 0.5f == doctest::Approx(width * 0.5f));
        CHECK(layout.centreX == doctest::Approx(width * 0.5f));
        CHECK(layout.bar.x >= 0.0f);
        CHECK(layout.bar.x + layout.bar.width <= width);
        CHECK(layout.titleY < layout.sceneY);
        CHECK(layout.sceneY < layout.bar.y);
        CHECK(layout.bar.y < layout.labelY);
        CHECK(layout.labelY < layout.percentY);
        CHECK(layout.percentY + layout.percentSize < height);
    }
}

TEST_CASE("the layout grows with the screen: at twice the width everything is twice the size")
{
    const LoadingLayout small = loadingLayout(1280.0f, 720.0f, 0.5f);
    const LoadingLayout big = loadingLayout(2560.0f, 1440.0f, 0.5f);
    CHECK(big.titleSize == doctest::Approx(small.titleSize * 2.0f));
    CHECK(big.bar.height == doctest::Approx(small.bar.height * 2.0f));
}
