// Tests of the analysis of frame thumbnails: where and when a cell jumped (and that a smooth move is not a jump), the difference of two frames, the stability of a region, and the brightness of a pixel.
#include <doctest/doctest.h>

#include <cmath>
#include "FakeThumbnails.hpp"
#include "zoom/server/analyze/Thumbnails.hpp"

using namespace Zoom;
using namespace ZoomTest;

TEST_CASE("the brightness of a pixel is the luma of its encoded values")
{
    const uint8_t white[4] = {255, 255, 255, 255};
    const uint8_t black[4] = {0, 0, 0, 255};
    const uint8_t red[4] = {255, 0, 0, 255};
    CHECK(encodedLuma(white) == doctest::Approx(1.0));
    CHECK(encodedLuma(black) == doctest::Approx(0.0));
    CHECK(encodedLuma(red) == doctest::Approx(0.2126));
}

TEST_CASE("the luma grid takes the mean of the cells under each cell of a coarser grid, and refuses a grid that cannot be")
{
    const ThumbnailSet set = makeThumbnails(4, 4, 1, 1, [](uint64_t, uint32_t x, uint32_t) { return static_cast<uint8_t>(x < 2 ? 0 : 255); });
    const std::vector<float> coarse = lumaGrid(set, {2, 1});
    REQUIRE(coarse.size() == 2);
    CHECK(coarse[0] == doctest::Approx(0.0f));
    CHECK(coarse[1] == doctest::Approx(1.0f));
    const std::vector<float> one = lumaGrid(set, {1, 1});
    CHECK(one[0] == doctest::Approx(0.5f));
    CHECK_THROWS_AS((void)lumaGrid(set, {0, 1}), std::invalid_argument);
    CHECK_THROWS_AS((void)lumaGrid(set, {5, 1}), std::invalid_argument);
    CHECK_THROWS_AS((void)lumaGrid(set, {1, 5}), std::invalid_argument);
}

TEST_CASE("a light that turns on in one frame is found: that frame, and that cell")
{
    const ThumbnailSet set = makeThumbnails(8, 4, 100, 160, [](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(frame >= 131 && x == 5 && y == 2 ? 200 : 20); });
    const TemporalResult result = analyzeTemporal(set, {8, 4}, 0.1);
    REQUIRE(result.frames.size() == 1);
    CHECK(result.frames[0].frame == 131);
    CHECK(result.frames[0].cells == 1);
    REQUIRE(result.cells.size() == 1);
    CHECK(result.cells[0].x == 5);
    CHECK(result.cells[0].y == 2);
    CHECK(result.cells[0].frame == 131);
    CHECK(result.cells[0].jumpCount == 1);
    CHECK(result.cells[0].maxChange == doctest::Approx((200.0 - 20.0) / 255.0));
    CHECK(result.framesLooked == 61);
    CHECK(result.changesLooked == 60);
    CHECK(result.cellsOver == 1);
}

TEST_CASE("a smooth move of the picture, every cell changing a little all the time, reports no jump above the threshold")
{
    // A bright band that moves one cell every 5 frames across a dark picture: every cell it passes changes by about the same amount, in a steady stream.
    const ThumbnailSet set = makeThumbnails(32, 4, 0, 159, [](uint64_t frame, uint32_t x, uint32_t) {
        const double position = static_cast<double>(frame) / 5.0; // cells
        const double distance = std::fabs(static_cast<double>(x) - position);
        return static_cast<uint8_t>(distance < 4.0 ? 20.0 + (4.0 - distance) * 12.0 : 20.0);
    });
    const TemporalResult result = analyzeTemporal(set, {32, 4}, 0.02);
    CHECK(result.cells.empty());
    CHECK(result.frames.empty());
    CHECK(result.changesLooked == 159);
}

TEST_CASE("a cell that flickers every frame is not a jump either: it changes as much as it usually does")
{
    const ThumbnailSet set = makeThumbnails(2, 2, 0, 39, [](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(x == 0 && y == 0 ? (frame % 2 == 0 ? 60 : 160) : 20); });
    const TemporalResult result = analyzeTemporal(set, {2, 2}, 0.1);
    CHECK(result.cells.empty());
}

TEST_CASE("a threshold decides what counts: a change under it is not listed, a change over it is")
{
    const ThumbnailSet set = makeThumbnails(2, 1, 0, 9, [](uint64_t frame, uint32_t x, uint32_t) { return static_cast<uint8_t>(x == 0 && frame >= 5 ? 40 : 20); }); // a change of 20/255 = 0.078
    CHECK(analyzeTemporal(set, {2, 1}, 0.1).cells.empty());
    CHECK(analyzeTemporal(set, {2, 1}, 0.05).cells.size() == 1);
    CHECK(analyzeTemporal(set, {2, 1}, 0.0).cells.size() == 1);
}

TEST_CASE("a gap in the frames is not a change from one frame to the next")
{
    ThumbnailSet set = makeThumbnails(2, 1, 0, 9, [](uint64_t, uint32_t, uint32_t) { return static_cast<uint8_t>(20); });
    // Frames 5 to 9 are made much brighter, and the frames between 4 and 5 are missing: the step is across the gap, so nobody saw it happen.
    for (size_t i = 5; i < set.frames.size(); ++i) {
        set.frames[i] += 100;
        for (size_t c = 0; c < 8; ++c) set.pixels[i * 8 + c] = 250;
    }
    const TemporalResult result = analyzeTemporal(set, {2, 1}, 0.05);
    CHECK(result.cells.empty());
    CHECK(result.changesLooked == 8); // 9 frames, one gap
}

TEST_CASE("no frames, or one, give nothing to compare")
{
    CHECK(analyzeTemporal(makeThumbnails(4, 4, 1, 0, [](uint64_t, uint32_t, uint32_t) { return uint8_t{0}; }), {4, 4}, 0.1).changesLooked == 0);
    const TemporalResult one = analyzeTemporal(makeThumbnails(4, 4, 7, 7, [](uint64_t, uint32_t, uint32_t) { return uint8_t{99}; }), {4, 4}, 0.1);
    CHECK(one.framesLooked == 1);
    CHECK(one.changesLooked == 0);
    CHECK(one.cells.empty());
}

TEST_CASE("the lists of an answer are cut at their limits and the rest is counted")
{
    // Every cell jumps once, in its own frame: more cells and frames than an answer lists.
    const uint32_t columns = 64;
    const uint32_t rows = 4;
    const ThumbnailSet set = makeThumbnails(columns, rows, 0, 300, [&](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(frame > static_cast<uint64_t>(y) * columns + x + 1 ? 200 : 20); });
    const TemporalResult result = analyzeTemporal(set, {columns, rows}, 0.1);
    CHECK(result.cellsOver == 256);
    CHECK(result.cells.size() == maxCellsListed);
    CHECK(result.framesOver == 256);
    CHECK(result.frames.size() == maxFramesListed);
}

TEST_CASE("the difference of two frames is region by region, the one that changed most first")
{
    const ThumbnailSet a = makeThumbnails(8, 4, 1, 1, [](uint64_t, uint32_t, uint32_t) { return uint8_t{50}; });
    const ThumbnailSet b = makeThumbnails(8, 4, 1, 1, [](uint64_t, uint32_t x, uint32_t y) { return static_cast<uint8_t>(x == 3 && y == 1 ? 250 : x == 6 && y == 3 ? 100 : 50); });
    const DiffResult diff = diffGrids(a.grid(0), b.grid(0), 8, 4, {8, 4}, 10);
    REQUIRE(diff.regions.size() == 2);
    CHECK(diff.regionsOver == 2);
    CHECK(diff.regions[0].x == 3);
    CHECK(diff.regions[0].y == 1);
    CHECK(diff.regions[0].lumaChange == doctest::Approx(200.0 / 255.0));
    CHECK(diff.regions[1].x == 6);
    CHECK(diff.maxLumaChange == doctest::Approx(200.0 / 255.0));
    CHECK(diff.meanLumaChange == doctest::Approx((200.0 + 50.0) / 255.0 / 32.0));
    CHECK(diffGrids(a.grid(0), b.grid(0), 8, 4, {8, 4}, 1).regions.size() == 1); // only the most
    CHECK(diffGrids(a.grid(0), a.grid(0), 8, 4, {8, 4}, 10).regions.empty());
    CHECK(diff.regions[0].lumaChange > 0); // b minus a
    CHECK(diffGrids(b.grid(0), a.grid(0), 8, 4, {8, 4}, 10).regions[0].lumaChange < 0);
    CHECK_THROWS_AS((void)diffGrids(a.grid(0), b.grid(0), 8, 4, {9, 4}, 10), std::invalid_argument);
}

TEST_CASE("a region is stable while its mean brightness stays within the allowed change, and the biggest change is told with its frame")
{
    const ThumbnailSet set = makeThumbnails(4, 4, 10, 30, [](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(x < 2 && y < 2 ? (frame >= 20 ? 120 : 20) : 20 + (frame % 3)); });
    const StableResult quiet = analyzeStable(set, {2, 2, 2, 2}, 0.05); // the other corner only flickers by a few levels
    CHECK(quiet.stable);
    CHECK(quiet.maxChange < 0.05);
    const StableResult jumped = analyzeStable(set, {0, 0, 2, 2}, 0.05);
    CHECK_FALSE(jumped.stable);
    CHECK(jumped.frame == 20);
    CHECK(jumped.maxChange == doctest::Approx(100.0 / 255.0));
    CHECK(jumped.changesLooked == 20);
    CHECK(analyzeStable(set, {0, 0, 2, 2}, 0.5).stable);
    CHECK_THROWS_AS((void)analyzeStable(set, {3, 3, 2, 2}, 0.1), std::invalid_argument);
    CHECK_THROWS_AS((void)analyzeStable(set, {0, 0, 0, 2}, 0.1), std::invalid_argument);
}
