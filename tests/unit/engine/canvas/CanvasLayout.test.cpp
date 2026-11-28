// Tests of CanvasLayout: how the canvas is laid out as rectangles of pixels.
#include <doctest/doctest.h>

#include <cmath>
#include "engine/canvas/CanvasLayout.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    CanvasItem rectItem(const Rect& area, const Color& color = Color::white())
    {
        CanvasItem item;
        item.kind = CanvasItem::Kind::Rect;
        item.area = area;
        item.color = color;
        return item;
    }

    CanvasItem textItem(const Vec2& position, const char* text, float size = 20.0f, TextAlign align = TextAlign::Left, const Color& color = Color::white())
    {
        CanvasItem item;
        item.kind = CanvasItem::Kind::Text;
        item.position = position;
        item.text = text;
        item.size = size;
        item.align = align;
        item.color = color;
        item.face = FontFace::builtIn();
        return item;
    }

    // The sheet of a font that is the whole atlas, as tests without a GPU use it.
    GlyphSheet alone(const OverlayFont& font) { return GlyphSheet(font); }

    float leftOf(const OverlayBuilder& builder, size_t quad) { return builder.vertices()[quad * 4].x; }
    float topOf(const OverlayBuilder& builder, size_t quad) { return builder.vertices()[quad * 4].y; }

} // namespace

TEST_CASE("the pixel height of a font is the size times the pixels in a unit, kept within what can be baked")
{
    CHECK(canvasPixelHeight(16.0f, 1.0f) == 16);
    CHECK(canvasPixelHeight(16.0f, 2.0f) == 32);
    CHECK(canvasPixelHeight(16.4f, 1.0f) == 16);
    CHECK(canvasPixelHeight(16.6f, 1.0f) == 17);
    CHECK(canvasPixelHeight(0.5f, 1.0f) == FontBank::smallestHeight);
    CHECK(canvasPixelHeight(5000.0f, 2.0f) == FontBank::largestHeight);
}

TEST_CASE("a text is split into lines at the new lines, and an empty text is one empty line")
{
    CHECK(splitLines("one") == std::vector<std::string_view>{"one"});
    CHECK(splitLines("a\nbb\nccc") == std::vector<std::string_view>{"a", "bb", "ccc"});
    CHECK(splitLines("a\n\nb") == std::vector<std::string_view>{"a", "", "b"});
    CHECK(splitLines("end\n") == std::vector<std::string_view>{"end", ""});
    CHECK(splitLines("") == std::vector<std::string_view>{""});
}

TEST_CASE("the extent of a text is its widest line and all its lines")
{
    const OverlayFont font(20);
    const TextExtent one = textExtent(font, "abc");
    CHECK(one.width == doctest::Approx(font.textWidth("abc")));
    CHECK(one.height == doctest::Approx(font.lineHeight()));
    const TextExtent three = textExtent(font, "a\nabcde\nab");
    CHECK(three.width == doctest::Approx(font.textWidth("abcde")));
    CHECK(three.height == doctest::Approx(3.0f * font.lineHeight()));
}

TEST_CASE("colours become bytes, and values outside 0 to 1 are held at the ends")
{
    const OverlayColor color = overlayColorOf(Color{1.0f, 0.5f, 0.0f, 0.25f});
    CHECK(color.r == 255);
    CHECK(color.g == 128);
    CHECK(color.b == 0);
    CHECK(color.a == 64);
    const OverlayColor outside = overlayColorOf(Color{2.0f, -1.0f, 0.0f, 9.0f});
    CHECK(outside.r == 255);
    CHECK(outside.g == 0);
    CHECK(outside.a == 255);
}

TEST_CASE("the fonts a canvas needs are one for each size of text, once, and the one that draws the rectangles")
{
    FontBank bank;
    CHECK(canvasFonts({}, 1.0f, bank).empty()); // an empty canvas needs nothing

    const std::vector<CanvasItem> items{textItem({0, 0}, "a", 20.0f), textItem({0, 0}, "b", 20.0f), textItem({0, 0}, "c", 30.0f), rectItem({0, 0, 1, 1})};
    const auto fonts = canvasFonts(items, 1.0f, bank);
    REQUIRE(fonts.size() == 3); // 20, 30, and the 12 for the rectangles
    CHECK(fonts[0]->pixelHeight() == 20);
    CHECK(fonts[1]->pixelHeight() == 30);
    CHECK(fonts[2]->pixelHeight() == 12);

    CHECK(canvasFonts(items, 2.0f, bank)[0]->pixelHeight() == 40); // twice the pixels in a unit, twice the pixel height
}

TEST_CASE("rectangles go on whole pixels, scaled by the pixels in a unit")
{
    FontBank bank;
    OverlayBuilder builder;
    const std::vector<CanvasItem> items{rectItem({10.4f, 20.6f, 30.0f, 5.0f})};
    buildCanvas(builder, items, 1.0f, bank, alone);
    REQUIRE(builder.quadCount() == 1);
    CHECK(leftOf(builder, 0) == 10.0f);
    CHECK(topOf(builder, 0) == 21.0f);
    CHECK(builder.vertices()[4 * 0 + 2].x == 40.0f); // right: round(40.4)
    CHECK(builder.vertices()[4 * 0 + 2].y == 26.0f); // bottom: round(25.6)

    OverlayBuilder fine;
    buildCanvas(fine, items, 2.0f, bank, alone);
    CHECK(leftOf(fine, 0) == 21.0f); // round(20.8)
    CHECK(fine.vertices()[2].x == 81.0f);

    OverlayBuilder tiny;
    buildCanvas(tiny, {rectItem({10.1f, 10.1f, 0.2f, 0.2f})}, 1.0f, bank, alone);
    CHECK(tiny.quadCount() == 0); // it covers no pixel
}

TEST_CASE("the colour of an item is the colour of its rectangles")
{
    FontBank bank;
    OverlayBuilder builder;
    buildCanvas(builder, {rectItem({0, 0, 10, 10}, Color{1.0f, 0.0f, 0.0f, 0.5f}), textItem({0, 0}, "x", 20.0f, TextAlign::Left, Color{0.0f, 1.0f, 0.0f})}, 1.0f, bank, alone);
    REQUIRE(builder.quadCount() == 2);
    CHECK(builder.vertices()[0].r == 255);
    CHECK(builder.vertices()[0].g == 0);
    CHECK(builder.vertices()[0].a == 128);
    CHECK(builder.vertices()[4].g == 255);
    CHECK(builder.vertices()[4].r == 0);
}

TEST_CASE("text is one rectangle for each visible letter, in the order drawn, and a finer screen draws bigger pictures of the same layout")
{
    FontBank bank;
    OverlayBuilder builder;
    buildCanvas(builder, {rectItem({0, 0, 5, 5}), textItem({100, 50}, "ab c", 20.0f), rectItem({0, 0, 3, 3})}, 1.0f, bank, alone);
    CHECK(builder.quadCount() == 1 + 3 + 1); // the space has no picture
    CHECK(leftOf(builder, 1) >= 100.0f);     // the letters start at the position

    OverlayBuilder fine;
    buildCanvas(fine, {textItem({100, 50}, "ab c", 20.0f)}, 2.0f, bank, alone);
    CHECK(fine.quadCount() == 3);
    CHECK(leftOf(fine, 0) >= 200.0f);        // the same place, twice the pixels
    const float width = fine.vertices()[2].x - fine.vertices()[0].x;
    const float ordinaryWidth = builder.vertices()[4 + 2].x - builder.vertices()[4].x;
    CHECK(width > ordinaryWidth * 1.5f);     // and bigger letters
}

TEST_CASE("text can end at the position or be centred on it, line by line, and a new line goes one line height lower")
{
    FontBank bank;
    const OverlayFont& font = bank.font(FontFace::builtIn(), 20);
    const float width = font.textWidth("MMMM");

    OverlayBuilder left;
    buildCanvas(left, {textItem({200, 40}, "MMMM")}, 1.0f, bank, alone);
    OverlayBuilder center;
    buildCanvas(center, {textItem({200, 40}, "MMMM", 20.0f, TextAlign::Center)}, 1.0f, bank, alone);
    OverlayBuilder right;
    buildCanvas(right, {textItem({200, 40}, "MMMM", 20.0f, TextAlign::Right)}, 1.0f, bank, alone);
    REQUIRE(left.quadCount() == 4);
    CHECK(leftOf(center, 0) == doctest::Approx(leftOf(left, 0) - width / 2.0f).epsilon(0.02).scale(10.0));
    CHECK(leftOf(right, 0) == doctest::Approx(leftOf(left, 0) - width).epsilon(0.02).scale(10.0));

    // Two lines: the second is one line height lower, and each line is centred on its own.
    OverlayBuilder lines;
    buildCanvas(lines, {textItem({200, 40}, "MMMM\nMM", 20.0f, TextAlign::Center)}, 1.0f, bank, alone);
    REQUIRE(lines.quadCount() == 6);
    CHECK(topOf(lines, 4) - topOf(lines, 0) == doctest::Approx(font.lineHeight()).scale(10.0));
    CHECK(leftOf(lines, 4) > leftOf(lines, 0)); // the short line starts further right
}

TEST_CASE("an item whose font is not in the atlas is skipped, and the others are still drawn")
{
    FontBank bank;
    OverlayBuilder builder;
    const std::vector<CanvasItem> items{textItem({0, 0}, "big", 60.0f), rectItem({0, 0, 10, 10}), textItem({0, 0}, "ok", 20.0f)};
    const auto missingBig = [](const OverlayFont& font) { return font.pixelHeight() == 60 ? GlyphSheet{} : GlyphSheet(font); };
    buildCanvas(builder, items, 1.0f, bank, missingBig);
    CHECK(builder.quadCount() == 1 + 2); // the rectangle and the two letters of "ok"

    OverlayBuilder none;
    buildCanvas(none, items, 1.0f, bank, [](const OverlayFont&) { return GlyphSheet{}; });
    CHECK(none.quadCount() == 0);
}

TEST_CASE("going through the lines without a list gives the same lines as splitting, however the text is cut")
{
    for (const char* text : {"one", "a\nbb\nccc", "a\n\nb", "end\n", "", "\n", "\n\n"}) {
        std::vector<std::string_view> seen;
        forEachLine(text, [&](std::string_view line) { seen.push_back(line); });
        INFO(text);
        CHECK(seen == splitLines(text));
    }
}

TEST_CASE("fonts are appended to the list that is given, once each, and what was in it stays")
{
    FontBank bank;
    const std::vector<CanvasItem> items{textItem({0, 0}, "a", 20.0f), textItem({0, 0}, "b", 30.0f), rectItem({0, 0, 1, 1})};
    const OverlayFont& other = bank.font(FontFace::builtIn(), 40);
    std::vector<const OverlayFont*> fonts{&other};
    addCanvasFonts(items, 1.0f, bank, fonts);
    REQUIRE(fonts.size() == 4); // the one that was there, 20, 30 and the 12 of the rectangles
    CHECK(fonts[0] == &other);
    CHECK(fonts[1]->pixelHeight() == 20);

    addCanvasFonts(items, 1.0f, bank, fonts); // again: nothing is repeated
    CHECK(fonts.size() == 4);
    const std::vector<CanvasItem> none;
    addCanvasFonts(none, 1.0f, bank, fonts);
    CHECK(fonts.size() == 4);
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("laying out the same canvas again allocates nothing: texts are not split into lists, and the builder keeps its room")
{
    FontBank bank;
    OverlayBuilder builder;
    const std::vector<CanvasItem> items{rectItem({0, 0, 50, 5}), textItem({10, 10}, "Coins 3/8", 20.0f), textItem({10, 40}, "two\nlines", 20.0f, TextAlign::Center),
                                        textItem({300, 10}, "right", 30.0f, TextAlign::Right)};
    std::vector<const OverlayFont*> fonts;
    const std::function<GlyphSheet(const OverlayFont&)> sheetOf = alone;
    const auto layout = [&] {
        fonts.clear();
        addCanvasFonts(items, 1.0f, bank, fonts);
        builder.clear();
        buildCanvas(builder, items, 1.0f, bank, sheetOf);
    };
    layout(); // the fonts are baked, and the lists grow, once
    const AllocationTotals before = allocationTotals();
    layout();
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
    CHECK(builder.quadCount() > 10);
}

TEST_CASE("measuring a text allocates nothing")
{
    FontBank bank;
    const OverlayFont& font = bank.font(FontFace::builtIn(), 20);
    const AllocationTotals before = allocationTotals();
    const TextExtent extent = textExtent(font, "some words\nand more words");
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
    CHECK(extent.height == doctest::Approx(2.0f * font.lineHeight()));
}
#endif
