// Tests of OverlayContent: the text, the numbers and the layout of the developer overlay.
#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <chrono>
#include <cstring>
#include <initializer_list>
#include <string>
#include <thread>
#include <vector>
#include "engine/overlay/OverlayRenderer.hpp"
#include "engine/input/ControlHints.hpp"

#include "engine/overlay/OverlayContent.hpp"
#include "engine/profiling/ProfilerImpl.hpp"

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

namespace {

    bool anyLineHas(const std::vector<OverlayLine>& lines, const std::string& part)
    {
        for (const OverlayLine& line : lines) {
            if (line.text.find(part) != std::string::npos) return true;
        }
        return false;
    }

    // A profiler that has finished one frame holding these scopes.
    void finishFrameWith(ProfilerImpl& profiler, std::initializer_list<ProfileScopeRecord> scopes)
    {
        profiler.startFrame(true);
        for (const ProfileScopeRecord& scope : scopes) profiler.begin(scope.name);
        for (size_t i = 0; i < scopes.size(); ++i) profiler.end();
        profiler.finishFrame();
    }

} // namespace

TEST_CASE("the pages go round: frame, scopes, gpu and passes, physics, topics, and the frame again")
{
    OverlayPage page = OverlayPage::Frame;
    std::vector<std::string> names;
    for (size_t i = 0; i < overlayPageCount; ++i) {
        names.push_back(overlayPageName(page));
        page = nextOverlayPage(page);
    }
    CHECK(page == OverlayPage::Frame);
    CHECK(names == std::vector<std::string>{"frame", "scopes", "gpu and passes", "physics", "topics"});
}

TEST_CASE("the scopes page says that the profiler is off, and how to turn it on")
{
    EngineStats stats;
    const std::vector<OverlayLine> without = overlayPageLines(OverlayPage::Scopes, stats, {});
    CHECK(anyLineHas(without, "the profiler is off"));
    CHECK(anyLineHas(without, "developer.profiler"));

    ProfilerImpl off;
    off.startFrame(false);
    off.finishFrame();
    OverlayView view;
    view.profiler = &off;
    CHECK(anyLineHas(overlayPageLines(OverlayPage::Scopes, stats, view), "the profiler is off"));
}

TEST_CASE("the scopes page lists the scopes of the last frame, indented by depth, with a bar for each, and the hitches")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Update");
    profiler.begin("Think");
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    profiler.end();
    profiler.end();
    profiler.finishFrame();

    OverlayView view;
    view.profiler = &profiler;
    const std::vector<OverlayLine> lines = overlayPageLines(OverlayPage::Scopes, EngineStats{}, view);
    CHECK(anyLineHas(lines, "scopes of the last frame (2 of them)"));
    CHECK(anyLineHas(lines, "Update "));
    CHECK(anyLineHas(lines, "  Think "));     // inside Update: two spaces more
    CHECK(anyLineHas(lines, "hitches 0"));
    for (const OverlayLine& line : lines) {
        if (line.text.rfind("Update", 0) == 0) CHECK(line.bar == doctest::Approx(1.0f)); // the longest scope fills the bar
        if (line.text.rfind("  Think", 0) == 0) CHECK(line.bar > 0.5f);                   // it took nearly all of its parent's time
    }
    for (const OverlayLine& line : lines) {
        const OverlayFont font(12);
        for (const char character : line.text) CHECK(font.glyph(character) != nullptr);
    }
}

TEST_CASE("the scopes page leaves out the tiny and the deep scopes and says how many more there were")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Outer");
    profiler.begin("Middle");
    profiler.begin("Inner");
    profiler.begin("Too deep");
    profiler.end();
    profiler.end();
    profiler.end();
    profiler.end();
    for (int i = 0; i < 30; ++i) {
        profiler.begin("Sibling");
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        profiler.end();
    }
    profiler.finishFrame();

    OverlayView view;
    view.profiler = &profiler;
    const std::vector<OverlayLine> lines = overlayPageLines(OverlayPage::Scopes, EngineStats{}, view);
    CHECK_FALSE(anyLineHas(lines, "Too deep"));          // deeper than the page shows
    CHECK(anyLineHas(lines, "... "));                    // more siblings than the lines it has
    CHECK(lines.size() <= 18 + 4);
}

TEST_CASE("the gpu page has a bar for each pass, as a share of the frame, and the table of what each pass drew")
{
    EngineStats stats;
    stats.gpuPassCount = 2;
    std::strcpy(stats.gpuPasses[0].name, "Frame");
    stats.gpuPasses[0].milliseconds = 4.0;
    std::strcpy(stats.gpuPasses[1].name, "Scene");
    stats.gpuPasses[1].milliseconds = 1.0;
    stats.passCount = 2;
    std::strcpy(stats.passes[0].name, "Scene");
    stats.passes[0].drawCalls = 30;
    stats.passes[0].triangles = 9000;
    stats.passes[0].entitiesSeen = 40;
    stats.passes[0].entitiesDrawn = 30;
    std::strcpy(stats.passes[1].name, "Tone mapping");
    stats.passes[1].drawCalls = 1;
    stats.passes[1].triangles = 1;

    const std::vector<OverlayLine> lines = overlayPageLines(OverlayPage::Gpu, stats, {});
    REQUIRE(lines.size() >= 5);
    CHECK(lines[0].text == "Frame 4.00 ms");
    CHECK(lines[0].bar == doctest::Approx(1.0f));
    CHECK(lines[1].text == "  Scene 1.00 ms");
    CHECK(lines[1].bar == doctest::Approx(0.25f));
    CHECK(anyLineHas(lines, "  Scene 30 | 9.0K | 30 of 40"));
    CHECK(anyLineHas(lines, "  Tone mapping 1 | 1 | 0 of 0"));
}

TEST_CASE("the gpu page says so when the GPU cannot time the passes, and still shows what was drawn")
{
    EngineStats stats;
    stats.passCount = 1;
    std::strcpy(stats.passes[0].name, "Scene");
    const std::vector<OverlayLine> lines = overlayPageLines(OverlayPage::Gpu, stats, {});
    CHECK(anyLineHas(lines, "cannot time"));
    CHECK(anyLineHas(lines, "  Scene 0"));
}

TEST_CASE("the physics page shows the bodies, the ones awake and asleep, and the steps")
{
    EngineStats stats;
    stats.physics.bodies = 100;
    stats.physics.awakeBodies = 30;
    stats.physics.steps = 2;
    stats.physics.stepMs = 1.25;
    stats.physics.threads = 6;
    const std::vector<OverlayLine> lines = overlayPageLines(OverlayPage::Physics, stats, {});
    CHECK(anyLineHas(lines, "bodies 100 | awake 30 | asleep 70"));
    CHECK(anyLineHas(lines, "steps this frame 2 | 1.25 ms"));
    CHECK(anyLineHas(lines, "threads 6"));
}

TEST_CASE("the frame page has no extra lines of its own: it is the overlay as it always was")
{
    CHECK(overlayPageLines(OverlayPage::Frame, EngineStats{}, {}).empty());
}

TEST_CASE("every page fits in the budget, and the page line says which page it is")
{
    StatsCollector collector;
    for (int i = 0; i < 120; ++i) collector.addFrameTime(10.0);
    const OverlayFont font(12);
    ProfilerImpl profiler;
    finishFrameWith(profiler, {{"Update"}, {"Render"}});

    size_t withoutLine = 0;
    {
        OverlayBuilder builder;
        buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font);
        withoutLine = builder.quadCount();
    }
    for (size_t i = 0; i < overlayPageCount; ++i) {
        OverlayBuilder builder;
        OverlayView view;
        view.page = static_cast<OverlayPage>(i);
        view.profiler = &profiler;
        view.pageLine = true;
        buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font, view);
        INFO(overlayPageName(view.page));
        CHECK(builder.quadCount() > 100);
        CHECK(builder.quadCount() < OverlayRenderer::maxQuads);
    }

    OverlayBuilder withLine;
    OverlayView view;
    view.pageLine = true;
    buildOverlay(withLine, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font, view);
    CHECK(withLine.quadCount() > withoutLine); // "page 1/4: frame" is more letters
}

TEST_CASE("frames over the hitch threshold are marked on the graph, and only while the profiler is on")
{
    StatsCollector collector;
    for (int i = 0; i < 119; ++i) collector.addFrameTime(10.0);
    collector.addFrameTime(60.0); // one slow frame

    ProfilerImpl profiler;
    profiler.configure(100, 30.0); // a fixed threshold of 30 ms
    finishFrameWith(profiler, {{"Update"}}); // one frame, so the detector has compared it with the threshold

    const OverlayFont font(12);
    const OverlayInfo info{"0.1.0", "GPU", "NULL", "ON", {}};
    OverlayBuilder plain, marked, off;
    OverlayView view;
    view.profiler = &profiler;
    buildOverlay(plain, collector, info, font);
    buildOverlay(marked, collector, info, font, view);
    CHECK(marked.quadCount() == plain.quadCount() + 1); // one mark, for the one slow frame

    ProfilerImpl stopped;
    stopped.startFrame(false);
    stopped.finishFrame();
    view.profiler = &stopped;
    buildOverlay(off, collector, info, font, view);
    CHECK(off.quadCount() == plain.quadCount());
}

TEST_CASE("the frame page shows what the frame allocated only when this build counts it")
{
    const OverlayInfo info{"0.1.0", "Test GPU", "VULKAN", "ON", {}};
    EngineStats stats;
    stats.allocations.allocations = 1234;
    stats.allocations.bytes = 5ull * 1024 * 1024;
    const auto has = [&](const EngineStats& s) {
        for (const std::string& line : overlayLines(s, info)) {
            if (line.find("allocs") != std::string::npos) return line;
        }
        return std::string();
    };
    CHECK(has(stats).empty()); // not counted: nothing to say

    stats.allocations.counted = true;
    CHECK(has(stats) == "allocs 1234 | 5.0 MB a frame");
}

TEST_CASE("a scope that allocated says how many times in the scopes page, and one that did not says nothing")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Quiet");
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    profiler.end();
    profiler.finishFrame();
    OverlayView view;
    view.profiler = &profiler;
    CHECK_FALSE(anyLineHas(overlayPageLines(OverlayPage::Scopes, EngineStats{}, view), "allocs"));
}

// --- The topics page ---

namespace {

    struct TopicsFixture {
        Telemetry core;
        OverlaySink sink{core.topics()};
        TopicsFixture() { core.addSink(sink); }

        void frame(uint64_t number, const std::function<void()>& emit)
        {
            core.beginFrame(number);
            emit();
            core.endFrame();
        }
        [[nodiscard]] std::vector<OverlayLine> lines()
        {
            OverlayView view;
            view.topics = &sink;
            return overlayPageLines(OverlayPage::Topics, EngineStats{}, view);
        }
    };

} // namespace

TEST_CASE("the topics page without a sink says the topics are not being read")
{
    CHECK(anyLineHas(overlayPageLines(OverlayPage::Topics, EngineStats{}, {}), "not being read"));
}

TEST_CASE("the topics page says there are none seen yet before the first frame")
{
    TopicsFixture f;
    f.core.topics().add({"x.one", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed});
    CHECK(anyLineHas(f.lines(), "1 topics, none seen yet"));
}

TEST_CASE("a topic registered by any code is listed with its label, value and unit, with no code of the overlay for it")
{
    TopicsFixture f;
    Topic& fuel = f.core.topics().add({"game.fuel", SignalKind::Metric, "game", TelemetryMode::Armed, false, TelemetryMode::Armed, "L", "Fuel left"});
    Topic& memory = f.core.topics().add({"game.cache", SignalKind::Metric, "game", TelemetryMode::Armed, false, TelemetryMode::Armed, "B", "Cache"});
    Topic& time = f.core.topics().add({"game.think", SignalKind::Metric, "game", TelemetryMode::Armed, false, TelemetryMode::Armed, "ms", "Think"});
    Topic& plain = f.core.topics().add({"game.score", SignalKind::Metric, "game", TelemetryMode::Armed, false, TelemetryMode::Armed});
    f.core.topics().add({"game.silent", SignalKind::Metric, "game", TelemetryMode::Armed, false, TelemetryMode::Armed});
    f.frame(1, [] {});
    f.frame(2, [&] {
        LENS_METRIC(fuel, 12.5);
        LENS_METRIC(memory, 3.0 * 1024 * 1024);
        LENS_METRIC(time, 0.25);
        LENS_METRIC(plain, 42.0);
    });
    const std::vector<OverlayLine> lines = f.lines();
    CHECK(anyLineHas(lines, "topics seen 4 of 5"));
    CHECK(anyLineHas(lines, "Fuel left 12.5 L"));
    CHECK(anyLineHas(lines, "Cache 3.0 MB"));
    CHECK(anyLineHas(lines, "Think 0.250 ms"));
    CHECK(anyLineHas(lines, "game.score 42")); // no label: the name
    CHECK_FALSE(anyLineHas(lines, "game.silent")); // never in a frame: not listed
}

TEST_CASE("the topics page lists as many as fit and says how many more")
{
    TopicsFixture f;
    std::vector<Topic*> topics;
    for (int i = 0; i < 40; ++i) topics.push_back(&f.core.topics().add({"many.t" + std::to_string(i), SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed}));
    f.frame(1, [] {});
    f.frame(2, [&] {
        for (Topic* topic : topics) LENS_METRIC(*topic, 1.0);
    });
    const std::vector<OverlayLine> lines = f.lines();
    CHECK(lines.size() <= 24 + 2);
    CHECK(anyLineHas(lines, "... 16 more"));
}

TEST_CASE("the topics page of the whole overlay fits and is drawn")
{
    TopicsFixture f;
    Topic& topic = f.core.topics().add({"x.one", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, "ms"});
    f.frame(1, [] {});
    f.frame(2, [&] { LENS_METRIC(topic, 1.0); });
    StatsCollector collector;
    const OverlayFont font(12);
    OverlayBuilder builder;
    OverlayView view;
    view.page = OverlayPage::Topics;
    view.topics = &f.sink;
    buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font, view);
    CHECK(builder.quadCount() > 50);
    CHECK(builder.quadCount() < OverlayRenderer::maxQuads);
}

TEST_CASE("a full topics page of many topics fits the overlay's room, and bad figures are shown without harm")
{
    TopicsFixture f;
    std::vector<Topic*> topics;
    for (int i = 0; i < 40; ++i) topics.push_back(&f.core.topics().add({"full.t" + std::to_string(i), SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, i % 2 == 0 ? unitBytes : unitMilliseconds}));
    f.frame(1, [] {});
    f.frame(2, [&] {
        for (Topic* topic : topics) LENS_METRIC(*topic, 123456789.0);
    });
    StatsCollector collector;
    const OverlayFont font(12);
    OverlayBuilder builder;
    OverlayView view;
    view.page = OverlayPage::Topics;
    view.topics = &f.sink;
    buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font, view);
    CHECK(builder.quadCount() < OverlayRenderer::maxQuads);

    TopicsFixture odd;
    Topic& bytes = odd.core.topics().add({"odd.bytes", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, unitBytes, "Bytes"});
    Topic& nan = odd.core.topics().add({"odd.nan", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, unitBytes, "Nan"});
    Topic& huge = odd.core.topics().add({"odd.huge", SignalKind::Metric, "test", TelemetryMode::Armed, false, TelemetryMode::Armed, unitBytes, "Huge"});
    odd.frame(1, [] {});
    odd.frame(2, [&] {
        LENS_METRIC(bytes, -5.0);
        LENS_METRIC(nan, std::nan(""));
        LENS_METRIC(huge, 1e300);
    });
    const std::vector<OverlayLine> lines = odd.lines();
    CHECK(anyLineHas(lines, "Bytes 0 B"));
    CHECK(anyLineHas(lines, "Nan 0 B"));
    CHECK(anyLineHas(lines, "Huge "));
}
