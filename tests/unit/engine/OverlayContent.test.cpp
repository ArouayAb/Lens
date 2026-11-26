// Tests of OverlayContent: the text, the numbers and the layout of the developer overlay.
#include <doctest/doctest.h>
#include "engine/OverlayRenderer.hpp"
#include "engine/ControlHints.hpp"

#include "engine/OverlayContent.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("every drawn letter becomes one rectangle, spaces none")
{
    const OverlayFont font(14);
    OverlayBuilder builder;
    builder.text(0.0f, 0.0f, font, "FPS 60", {255, 255, 255, 255});
    CHECK(builder.quadCount() == 5); // F P S 6 0, the space draws nothing
    CHECK(builder.vertices().size() == 20);

    builder.rect(10.0f, 20.0f, 30.0f, 40.0f, {1, 2, 3, 4}, font);
    CHECK(builder.quadCount() == 6);
    const OverlayVertex& corner = builder.vertices()[20];
    CHECK(corner.x == doctest::Approx(10.0f));
    CHECK(corner.y == doctest::Approx(20.0f));
    CHECK(corner.r == 1);
    CHECK(corner.a == 4);
    CHECK(builder.vertices()[22].x == doctest::Approx(40.0f)); // the opposite corner
    CHECK(builder.vertices()[22].y == doctest::Approx(60.0f));

    builder.clear();
    CHECK(builder.quadCount() == 0);
    builder.text(0.0f, 0.0f, font, "\xE9\n", {255, 255, 255, 255}); // characters the font does not have draw nothing
    CHECK(builder.quadCount() == 0);
}

TEST_CASE("letters are drawn at whole pixel positions, one advance apart")
{
    const OverlayFont font(15);
    OverlayBuilder builder;
    builder.text(100.0f, 50.0f, font, "MMMM", {255, 255, 255, 255});
    REQUIRE(builder.quadCount() == 4);
    const auto& v = builder.vertices();
    for (size_t i = 0; i < 4; ++i) {
        CHECK(v[i * 4].x == doctest::Approx(std::round(v[i * 4].x))); // crisp: no fraction of a pixel
        CHECK(v[i * 4].y == doctest::Approx(std::round(v[i * 4].y)));
        // The picture is drawn at its own size in the atlas: one atlas pixel is one screen pixel.
        const BakedGlyph& m = *font.glyph('M');
        CHECK(v[i * 4 + 1].x - v[i * 4].x == doctest::Approx(m.x1 - m.x0));
        CHECK(v[i * 4 + 3].y - v[i * 4].y == doctest::Approx(m.y1 - m.y0));
    }
    // Neighbouring letters are one advance apart, to within the rounding of each position.
    CHECK(std::abs((v[4].x - v[0].x) - font.advance()) <= 1.0f);
    CHECK(std::abs((v[12].x - v[0].x) - 3.0f * font.advance()) <= 1.0f);
}

TEST_CASE("sizes and counts are written in readable units")
{
    CHECK(formatBytes(512) == "512 B");
    CHECK(formatBytes(1536) == "1.5 KB");
    CHECK(formatBytes(12'900'000) == "12.3 MB");
    CHECK(formatBytes(3ull * 1024 * 1024 * 1024) == "3.00 GB");
    CHECK(formatCount(950) == "950");
    CHECK(formatCount(1234) == "1.2K");
    CHECK(formatCount(3'400'000) == "3.4M");
}

TEST_CASE("the overlay shows the main numbers")
{
    EngineStats stats;
    stats.fps = 59.94;
    stats.frameTime.average = 16.68;
    stats.drawCalls = 12;
    stats.triangles = 1500;
    stats.entities = 20;
    stats.memory.gpuUsed = 12ull * 1024 * 1024;
    stats.memory.gpuBudget = 2ull * 1024 * 1024 * 1024;
    stats.cpuLoad = 0.5;
    const OverlayInfo info{"0.1.0", "Test GPU", "VULKAN", "ON", {}};

    const std::vector<std::string> lines = overlayLines(stats, info);
    const auto has = [&](const std::string& part) {
        for (const std::string& line : lines) {
            if (line.find(part) != std::string::npos) return true;
        }
        return false;
    };
    CHECK(has("Test GPU"));
    CHECK(has("vsync ON"));
    CHECK(has("59.9 fps"));
    CHECK(has("draws 12"));
    CHECK(has("triangles 1.5K"));
    CHECK(has("entities 20"));
    CHECK(has("12.0 MB of 2.00 GB"));
    CHECK(has("cpu 0.50 cores"));

    const OverlayFont font(12);
    for (const std::string& line : lines) {
        for (const char character : line) CHECK(font.glyph(character) != nullptr); // everything shown can be drawn
    }
}

TEST_CASE("the overlay font size depends on the screen's pixel density, not on the size of the picture")
{
    CHECK(overlayFontHeight(1.0f) == 12);           // an ordinary screen: 12 pixels
    CHECK(overlayFontHeight(2.0f) == 24);           // a Retina screen: the same 12 points, twice the pixels
    CHECK(overlayFontHeight(1.5f) == 18);
    CHECK(overlayFontHeight(2.0f, 1.0f) == overlayFontHeight(2.0f)); // the size of the window is not an input at all

    CHECK(overlayFontHeight(1.0f, 2.0f) == 24);     // the user's overlay scale multiplies it
    CHECK(overlayFontHeight(2.0f, 0.5f) == 12);
    CHECK(overlayFontHeight(0.01f) == 8);           // limits: never unreadably small
    CHECK(overlayFontHeight(100.0f, 4.0f) == 128);  // or huge
    CHECK(overlayFontHeight(std::nanf("")) == 12);  // nonsense falls back to the default
    CHECK(overlayFontHeight(-1.0f) == 12);
}

TEST_CASE("the whole overlay fits in the budget and the panel holds all the text")
{
    StatsCollector collector;
    for (int i = 0; i < 200; ++i) collector.addFrameTime(8.0 + static_cast<double>(i % 5));
    const OverlayFont font(overlayFontHeight(1.0f));
    OverlayBuilder builder;
    buildOverlay(builder, collector, {"0.1.0", "Test GPU", "VULKAN", "ON", {}}, font);

    CHECK(builder.quadCount() > 100);
    CHECK(builder.quadCount() < OverlayRenderer::maxQuads);
    // The first rectangle is the panel; every other rectangle lies inside it.
    const auto& v = builder.vertices();
    const float panelRight = v[1].x;
    const float panelBottom = v[2].y;
    for (size_t quad = 1; quad < builder.quadCount(); ++quad) {
        CHECK(v[quad * 4].x >= v[0].x);
        CHECK(v[quad * 4 + 2].x <= panelRight + 0.01f);
        CHECK(v[quad * 4 + 2].y <= panelBottom + 0.01f);
    }
    // Small: the panel is a fraction of a 1280 x 720 picture.
    CHECK(panelRight < 0.4f * 1280.0f);
    CHECK(panelBottom < 0.5f * 720.0f);
}

TEST_CASE("a frame-time bar has the height of the frame time")
{
    StatsCollector collector;
    collector.addFrameTime(17.0); // half of the 34 ms the graph shows
    const OverlayFont font(overlayFontHeight(1.0f));
    OverlayBuilder builder;
    buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font);

    // The only green rectangle is the bar (17 ms is the limit of "good"). Its height is half of the graph's height.
    const float graphHeight = std::round(font.lineHeight() * 2.5f);
    const auto& v = builder.vertices();
    int bars = 0;
    for (size_t quad = 0; quad < builder.quadCount(); ++quad) {
        const OverlayVertex& corner = v[quad * 4];
        if (corner.r == 90 && corner.g == 200 && corner.b == 100) {
            ++bars;
            CHECK(v[quad * 4 + 2].y - corner.y == doctest::Approx(graphHeight * 0.5f));
        }
    }
    CHECK(bars == 1);
}

TEST_CASE("the overlay's controls are wrapped to a width, and an entry is never split")
{
    const std::vector<ControlHintEntry> entries{{"F3", "overlay"}, {"W A S D", "move"}, {"R", "new round"}, {"Esc", "quit"}, {"F5", "save settings"}};

    const std::vector<std::string> wide = controlsLines(entries, 200);
    REQUIRE(wide.size() == 1);
    CHECK(wide[0] == "[F3] overlay  [W A S D] move  [R] new round  [Esc] quit  [F5] save settings");

    const std::vector<std::string> narrow = controlsLines(entries, 30);
    REQUIRE(narrow.size() >= 3);
    for (const std::string& line : narrow) {
        CHECK(line.size() <= 30);
        CHECK(line.front() == '['); // every line starts with a whole entry
        CHECK(line.find(']') != std::string::npos);     // and holds at least one complete entry
    }
    // Nothing was lost or changed: the lines, put back together, hold every entry.
    std::string joined;
    for (const std::string& line : narrow) joined += line + "  ";
    for (const ControlHintEntry& entry : entries) CHECK(joined.find(formatControl(entry)) != std::string::npos);

    CHECK(controlsLines({}, 40).empty());
    // An entry longer than the width still gets a line of its own.
    CHECK(controlsLines({{"Space", "a description much longer than the width"}}, 10).size() == 1);
}

TEST_CASE("the overlay panel grows to hold the controls, in their own colour")
{
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayFont font(overlayFontHeight(1.0f));

    OverlayBuilder without;
    buildOverlay(without, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font);
    OverlayBuilder with;
    buildOverlay(with, collector, {"0.1.0", "GPU", "NULL", "ON", {"[F3] overlay  [R] new round", "[Esc] quit"}}, font);

    CHECK(with.quadCount() > without.quadCount());
    CHECK(with.vertices()[2].y > without.vertices()[2].y + 2.0f * font.lineHeight()); // the panel (the first rectangle) is taller

    int controlsLetters = 0;
    for (const OverlayVertex& vertex : with.vertices()) {
        if (vertex.r == 150 && vertex.g == 190 && vertex.b == 230) ++controlsLetters; // the colour of the controls
    }
    CHECK(controlsLetters > 4 * 20); // four corners for each of the letters
}

TEST_CASE("the overlay shows the GPU times when there are some")
{
    EngineStats stats;
    const OverlayInfo info{"0.1.0", "GPU", "VULKAN", "ON", {}};
    const auto hasGpuLine = [&] {
        for (const std::string& line : overlayLines(stats, info)) {
            if (line.rfind("gpu ", 0) == 0 && line.find("memory") == std::string::npos) return line; // not the "gpu memory" line
        }
        return std::string{};
    };
    CHECK(hasGpuLine().empty()); // nothing to show: no line (a GPU without timestamps)

    stats.gpuPassCount = 2;
    std::snprintf(stats.gpuPasses[0].name, sizeof(stats.gpuPasses[0].name), "Frame");
    stats.gpuPasses[0].milliseconds = 0.97;
    std::snprintf(stats.gpuPasses[1].name, sizeof(stats.gpuPasses[1].name), "Scene");
    stats.gpuPasses[1].milliseconds = 0.31;
    CHECK(hasGpuLine() == "gpu Frame 0.97 | Scene 0.31 ms");
}

TEST_CASE("a font that is part of a bigger atlas is read at its place: coordinates move by where it starts and divide by the size of the atlas")
{
    const OverlayFont font(14);
    OverlayBuilder alone;
    alone.text(0.0f, 0.0f, font, "M", {});
    OverlayBuilder placed;
    const float width = static_cast<float>(font.atlas().width);
    const float height = static_cast<float>(font.atlas().height);
    placed.text(0.0f, 0.0f, GlyphSheet(font, 0.0f, height, width, height * 2.0f), "M", {}); // the second picture of two, stacked
    REQUIRE(alone.quadCount() == 1);
    REQUIRE(placed.quadCount() == 1);
    CHECK(placed.vertices()[0].u == doctest::Approx(alone.vertices()[0].u));                       // the same column
    CHECK(placed.vertices()[0].v == doctest::Approx(0.5f + alone.vertices()[0].v / 2.0f));         // half way down, and half as tall
    CHECK(placed.vertices()[0].x == alone.vertices()[0].x);                                        // where it is drawn does not change

    OverlayBuilder block;
    block.rect(0, 0, 4, 4, {}, GlyphSheet(font, 0.0f, height, width, height * 2.0f));
    CHECK(block.vertices()[0].v > 0.5f); // the solid block of the second picture
}

TEST_CASE("a new line in a text starts the next line under the first, one line height lower")
{
    const OverlayFont font(16);
    OverlayBuilder builder;
    builder.text(10.0f, 20.0f, font, "MM\nM", {});
    REQUIRE(builder.quadCount() == 3);
    const auto& v = builder.vertices();
    CHECK(v[8].x == doctest::Approx(v[0].x));                                          // the third letter starts where the first did
    CHECK(v[8].y - v[0].y == doctest::Approx(font.lineHeight()).scale(10.0));          // one line lower
    CHECK(v[4].x > v[0].x);                                                            // and the second is next to the first
}

TEST_CASE("the rectangles of a builder can be cut back")
{
    const OverlayFont font(12);
    OverlayBuilder builder;
    for (int i = 0; i < 10; ++i) builder.rect(0, 0, 1, 1, {}, font);
    builder.truncate(20);
    CHECK(builder.quadCount() == 10); // nothing to cut
    builder.truncate(4);
    CHECK(builder.quadCount() == 4);
    builder.truncate(0);
    CHECK(builder.quadCount() == 0);
}
