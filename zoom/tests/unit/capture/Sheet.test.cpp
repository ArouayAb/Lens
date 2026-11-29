// Tests of the contact sheet: how the pictures are laid out, that each is where it should be, that the frame numbers are drawn, that the same pictures give the same sheet, and the refusals.
#include <doctest/doctest.h>

#include "zoom/server/capture/Sheet.hpp"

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

    const uint8_t* pixelOf(const Image& image, uint32_t x, uint32_t y) { return image.rgba.data() + (static_cast<size_t>(y) * image.width + x) * 4; }

} // namespace

TEST_CASE("the layout is as square as it can be unless the columns are given, and has room for the gaps")
{
    SheetLayout layout = layoutSheet(12, 100, 50, 0);
    CHECK(layout.columns == 4); // 12 pictures: 4 by 3
    CHECK(layout.rows == 3);
    CHECK(layout.width == 4 * (100 + sheetGap) + sheetGap);
    CHECK(layout.height == 3 * (50 + sheetGap) + sheetGap);
    CHECK(layoutSheet(12, 100, 50, 6).rows == 2);
    CHECK(layoutSheet(5, 100, 50, 3).rows == 2);       // the last row is not full
    CHECK(layoutSheet(2, 100, 50, 16).columns == 2);   // not more columns than pictures
    CHECK(layoutSheet(1, 100, 50, 0).columns == 1);
}

TEST_CASE("a sheet that is too big, or has nothing in it, is refused with the reason")
{
    CHECK_THROWS_AS((void)layoutSheet(0, 100, 50, 0), std::invalid_argument);
    CHECK_THROWS_AS((void)layoutSheet(4, 0, 50, 0), std::invalid_argument);
    CHECK_THROWS_WITH_AS((void)layoutSheet(64, 1000, 1000, 8), doctest::Contains("smaller scale"), std::invalid_argument);
    CHECK_NOTHROW((void)layoutSheet(1, largestSheetSide - 2 * sheetGap, 10, 1)); // exactly as wide as allowed
    CHECK_THROWS_AS((void)layoutSheet(1, largestSheetSide - sheetGap, 10, 1), std::invalid_argument);
}

TEST_CASE("each picture is copied to its own place, in rows, with the grey between them")
{
    std::vector<SheetCell> cells;
    for (uint8_t i = 0; i < 5; ++i) cells.push_back({flat(40, 30, static_cast<uint8_t>(60 + i * 40)), static_cast<uint64_t>(i)});
    const Image sheet = composeSheet(cells, 3, false);
    const SheetLayout layout = layoutSheet(5, 40, 30, 3);
    CHECK(sheet.width == layout.width);
    CHECK(sheet.height == layout.height);
    for (uint32_t i = 0; i < 5; ++i) {
        const uint32_t x = sheetGap + (i % 3) * (40 + sheetGap);
        const uint32_t y = sheetGap + (i / 3) * (30 + sheetGap);
        CHECK(pixelOf(sheet, x + 20, y + 15)[0] == 60 + i * 40); // the middle of the cell
        CHECK(pixelOf(sheet, x, y)[0] == 60 + i * 40);           // and its corner: nothing was drawn over it
    }
    CHECK(pixelOf(sheet, 0, 0)[0] == 24);                         // the gap
    CHECK(pixelOf(sheet, sheet.width - 1, sheet.height - 1)[0] == 24); // and the empty place of the last row
}

TEST_CASE("the frame number is drawn white on a black bar at the corner of each picture, and bigger for taller pictures")
{
    std::vector<SheetCell> cells = {{flat(120, 120, 128), 7}, {flat(120, 120, 128), 1234}};
    const Image sheet = composeSheet(cells, 2, true);
    const Image bare = composeSheet(cells, 2, false);
    CHECK(sheet.rgba != bare.rgba);
    size_t white = 0;
    size_t black = 0;
    for (uint32_t y = sheetGap; y < sheetGap + 20; ++y) {
        for (uint32_t x = sheetGap; x < sheetGap + 40; ++x) {
            white += pixelOf(sheet, x, y)[0] == 255 ? 1 : 0;
            black += pixelOf(sheet, x, y)[0] == 0 ? 1 : 0;
        }
    }
    CHECK(white > 10);
    CHECK(black > white); // the bar behind the digits
    CHECK(pixelOf(sheet, sheetGap + 100, sheetGap + 100)[0] == 128); // the rest of the picture is untouched
    // a number of four digits has a wider bar than one digit
    Image canvas = flat(200, 40, 100);
    const uint32_t one = drawNumber(canvas, 0, 0, 7, 2);
    const uint32_t four = drawNumber(canvas, 0, 20, 1234, 2);
    CHECK(four > one);
}

TEST_CASE("the same pictures give the same sheet, and a label is cut where the picture ends instead of writing outside it")
{
    std::vector<SheetCell> cells = {{flat(30, 30, 90), 99}, {flat(30, 30, 200), 100}};
    CHECK(composeSheet(cells, 0, true).rgba == composeSheet(cells, 0, true).rgba);
    Image tiny = flat(4, 4, 50);
    CHECK_NOTHROW(drawNumber(tiny, 2, 2, 123456789, 3)); // a bar bigger than the picture
    CHECK(tiny.rgba.size() == 4 * 4 * 4);
}

TEST_CASE("pictures of different sizes, or a picture whose bytes are not its size, cannot be a sheet")
{
    CHECK_THROWS_AS((void)composeSheet({{flat(10, 10, 1), 0}, {flat(10, 11, 1), 1}}, 0, true), std::invalid_argument);
    Image broken = flat(10, 10, 1);
    broken.rgba.pop_back();
    CHECK_THROWS_AS((void)composeSheet({{flat(10, 10, 1), 0}, {broken, 1}}, 0, true), std::invalid_argument);
    CHECK_THROWS_AS((void)composeSheet({}, 0, true), std::invalid_argument);
}
