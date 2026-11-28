// Tests of the public API: the canvas (text and rectangles over the game) and fonts. What is drawn is checked in real pictures (they skip where there
// is no GPU).
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <lens/lens.hpp>
#include <vector>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    const std::string fontFile = std::string(LENS_RESOURCE_DIR) + "/fonts/RobotoMono-Regular.ttf";

    // The smallest window the settings allow, and so the screen of a headless engine in these tests: 160 units wide and high.
    constexpr int side = 160;

    // A picture of an empty scene with what `setup` draws on the canvas, on a real GPU. The screen of the canvas is `screen` units wide and high (a
    // headless engine has the size of the window the settings ask for); the picture is `picture` pixels. Empty without a GPU.
    template <typename Setup>
    std::vector<uint8_t> renderCanvas(Setup setup, int screen = side, int picture = side)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.windowSize = {screen, screen};
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        REQUIRE(engine->beginFrame());
        setup(*engine);
        return engine->renderToImage({picture, picture});
    }

    struct Box {
        int left{1 << 30}, top{1 << 30}, right{-1}, bottom{-1}; // the pixels that are brighter than the background
        int count{0};
    };

    // Where the picture is brighter than `threshold` in green (the background of an empty scene is nearly black).
    Box brightBox(const std::vector<uint8_t>& image, int size, int threshold = 100)
    {
        Box box;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                if (pixelAt(image, size, x, y).g > threshold) {
                    box.left = std::min(box.left, x);
                    box.right = std::max(box.right, x);
                    box.top = std::min(box.top, y);
                    box.bottom = std::max(box.bottom, y);
                    ++box.count;
                }
            }
        }
        return box;
    }

} // namespace

TEST_CASE("the canvas of an engine without a window is as big as the window the settings ask for, and measuring gives sizes that grow with the text")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.graphics.windowSize = {640, 360};
    Ptr<Engine> engine = Engine::create(config);
    Canvas& canvas = engine->canvas();
    CHECK(canvas.size() == Size{640.0f, 360.0f});

    const Size short_ = canvas.measure("abc", {.size = 20.0f});
    const Size long_ = canvas.measure("abcabc", {.size = 20.0f});
    CHECK(short_.width > 0.0f);
    CHECK(long_.width == doctest::Approx(short_.width * 2.0f));
    CHECK(canvas.measure("abc", {.size = 40.0f}).width > short_.width * 1.8f);
    CHECK(canvas.measure("abc").width > 0.0f); // the default style
    CHECK(canvas.measure(std::string("abc"), {.size = 20.0f}) == short_);
    CHECK(canvas.measure("a\nb", {.size = 20.0f}).height == doctest::Approx(canvas.measure("a", {.size = 20.0f}).height * 2.0f));
    CHECK(canvas.measure("", {}) == Size{});

    // Drawing on a null backend does nothing visible and does not fail; the canvas is empty again after the frame.
    CHECK(engine->beginFrame());
    canvas.text({10, 10}, "Hello");
    canvas.text({10, 40}, std::string("Hello"), {.color = Color::red()});
    canvas.rect({0, 0, 10, 10}, Color::blue());
    engine->endFrame();
}

TEST_CASE("fonts are loaded from a file, found by name, shared and released, and a file that is not a font is reported")
{
    Ptr<Engine> engine = makeNullEngine();
    Assets& assets = engine->assets();

    const FontHandle font = assets.loadFont(fontFile.c_str(), "mono");
    REQUIRE(font.valid());
    CHECK(assets.findFont("mono") == font);
    CHECK(assets.loadFont(fontFile.c_str()) == font); // the same file again: the same font, one more reference
    CHECK(assets.release(font));
    CHECK(assets.findFont("mono") == font); // one reference is left
    CHECK(assets.release(font));
    CHECK_FALSE(assets.findFont("mono").valid());
    CHECK_FALSE(assets.release(font)); // released twice

    CHECK_FALSE(assets.loadFont("/definitely/not/here.ttf").valid());
    CHECK(std::string(lastError()).find("here.ttf") != std::string::npos); // it says which file
    const auto junk = writeTempFile("lens_api_junk.ttf", std::string(300, 'z'));
    CHECK_FALSE(assets.loadFont(junk.string().c_str()).valid());
    CHECK(std::string(lastError()).find("could not be read") != std::string::npos);
    std::filesystem::remove(junk);

    // Text in a loaded font, a released one and a font that never was is measured and drawn without trouble (the engine's font stands in).
    const FontHandle again = assets.loadFont(fontFile.c_str());
    engine->canvas().text({0, 0}, "x", {.font = again});
    assets.release(again);
    engine->canvas().text({0, 0}, "x", {.font = again});
    CHECK(engine->canvas().measure("x", {.font = again}).width > 0.0f);
}

TEST_CASE("in a picture a rectangle is where it was drawn, in its colour, and a see-through one lets the picture show")
{
    const auto picture = renderCanvas([](Engine& engine) {
        engine.canvas().rect({10, 20, 30, 12}, Color::red());
        engine.canvas().rect({60, 20, 30, 12}, Color{1.0f, 1.0f, 1.0f, 0.5f});
    });
    if (picture.empty()) return;
    const Pixel inside = pixelAt(picture, side, 25, 26);
    CHECK(inside.r > 240);
    CHECK(inside.g < 20);
    CHECK(pixelAt(picture, side, 9, 26).r < 40);   // just left of it
    CHECK(pixelAt(picture, side, 25, 19).r < 40);  // just above
    CHECK(pixelAt(picture, side, 25, 32).r < 40);  // just below
    CHECK(pixelAt(picture, side, 40, 26).r < 40);  // just right
    const Pixel glass = pixelAt(picture, side, 75, 26);
    CHECK(glass.g > 90);
    CHECK(glass.g < 220); // about half of white over black, not white
}

TEST_CASE("in a picture text is drawn where it was put, inside the room that measure said it needs, and bigger text covers more")
{
    const Size room = [] {
        Ptr<Engine> engine = makeNullEngine();
        return engine->canvas().measure("HHHH", {.size = 24.0f});
    }();
    const auto small = renderCanvas([](Engine& engine) { engine.canvas().text({20, 30}, "HHHH", {.size = 24.0f}); });
    if (small.empty()) return;
    const Box box = brightBox(small, side);
    REQUIRE(box.count > 50);
    CHECK(box.left >= 20 - 1);
    CHECK(box.top >= 30 - 1);
    CHECK(box.right <= 20 + static_cast<int>(room.width) + 1);
    CHECK(box.bottom <= 30 + static_cast<int>(room.height) + 1);

    const auto large = renderCanvas([](Engine& engine) { engine.canvas().text({4, 4}, "HH", {.size = 40.0f}); });
    const auto smaller = renderCanvas([](Engine& engine) { engine.canvas().text({4, 4}, "HH", {.size = 20.0f}); });
    CHECK(brightBox(large, side).count > brightBox(smaller, side).count * 3); // twice the height: about four times the pixels
}

TEST_CASE("in a picture text ends at its position, or is centred on it, as asked")
{
    const auto right = renderCanvas([](Engine& engine) { engine.canvas().text({150, 10}, "HHHH", {.size = 20.0f, .align = TextAlign::Right}); });
    if (right.empty()) return;
    const Box rightBox = brightBox(right, side);
    CHECK(rightBox.right <= 150);
    CHECK(rightBox.right >= 150 - 6); // the last letter has a little room on its right

    const auto center = renderCanvas([](Engine& engine) { engine.canvas().text({80, 10}, "HHHH", {.size = 20.0f, .align = TextAlign::Center}); });
    const Box centerBox = brightBox(center, side);
    CHECK(std::abs((centerBox.left + centerBox.right) / 2 - 80) <= 4);
}

TEST_CASE("in a picture a new line goes under the text, and each line is centred on its own")
{
    const auto picture = renderCanvas([](Engine& engine) { engine.canvas().text({80, 8}, "HHHHHH\nHH", {.size = 16.0f, .align = TextAlign::Center}); });
    if (picture.empty()) return;
    const Box all = brightBox(picture, side);
    REQUIRE(all.count > 50);
    // The second line is a lower band that is narrower than the first.
    int firstLineWidth = 0;
    int secondLineWidth = 0;
    for (int y = all.top; y <= all.bottom; ++y) {
        int left = 1 << 30, right = -1;
        for (int x = 0; x < side; ++x) {
            if (pixelAt(picture, side, x, y).g > 100) { left = std::min(left, x); right = std::max(right, x); }
        }
        if (right < 0) continue;
        if (y < all.top + 8) firstLineWidth = std::max(firstLineWidth, right - left);
        if (y > all.bottom - 8) secondLineWidth = std::max(secondLineWidth, right - left);
    }
    CHECK(firstLineWidth > secondLineWidth * 2);
}

TEST_CASE("in a picture the canvas is shown fitted to the picture, and a font that was loaded draws like the engine's")
{
    // The screen is 160 units and the picture 320 pixels: a unit is two pixels.
    const auto picture = renderCanvas([](Engine& engine) { engine.canvas().rect({10, 10, 10, 10}, Color::white()); }, side, 2 * side);
    if (picture.empty()) return;
    const Box box = brightBox(picture, 2 * side);
    CHECK(box.left == 20);
    CHECK(box.top == 20);
    CHECK(box.right == 39);
    CHECK(box.bottom == 39);

    const auto builtIn = renderCanvas([](Engine& engine) { engine.canvas().text({8, 8}, "Lens 12", {.size = 20.0f}); });
    const auto loaded = renderCanvas([](Engine& engine) {
        const FontHandle font = engine.assets().loadFont(fontFile.c_str());
        engine.canvas().text({8, 8}, "Lens 12", {.font = font, .size = 20.0f});
    });
    CHECK(builtIn == loaded); // the same font file: the same pixels
}

TEST_CASE("the canvas is empty again after every frame: what was drawn is shown once")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Vulkan;
    config.settings.graphics.toneMapper = ToneMapper::Linear;
    config.settings.graphics.windowSize = {side, side};
    config.clock.fixed = true;
    Engine* raw = createEngine(config);
    if (raw == nullptr) {
        MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
        return;
    }
    Ptr<Engine> engine(raw);
    REQUIRE(engine->beginFrame());
    engine->canvas().rect({0, 0, side, side}, Color::white());
    CHECK(brightBox(engine->renderToImage({side, side}), side).count == side * side); // shown...
    engine->endFrame();
    REQUIRE(engine->beginFrame());
    CHECK(brightBox(engine->renderToImage({side, side}), side).count == 0);       // ...and gone in the next frame
}
