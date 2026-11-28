// Tests of CanvasImpl: what a game draws on the canvas, until the renderer draws it.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include "engine/canvas/CanvasImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Fixture {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        CanvasImpl canvas{assets};
    };

    const std::string fontFile = std::string(LENS_RESOURCE_DIR) + "/fonts/RobotoMono-Regular.ttf";

} // namespace

TEST_CASE("the canvas knows how big its screen is, and a pixel density that does not make sense becomes 1")
{
    Fixture f;
    f.canvas.setScreen({800.0f, 600.0f}, 2.0f);
    CHECK(f.canvas.size() == Size{800.0f, 600.0f});
    CHECK(f.canvas.pixelsPerUnit() == 2.0f);
    f.canvas.setScreen({800.0f, 600.0f}, 0.0f);
    CHECK(f.canvas.pixelsPerUnit() == 1.0f);
    f.canvas.setScreen({800.0f, 600.0f}, std::numeric_limits<float>::quiet_NaN());
    CHECK(f.canvas.pixelsPerUnit() == 1.0f);
}

TEST_CASE("rectangles and text are kept in the order they were drawn, with what they need to be drawn later")
{
    Fixture f;
    f.canvas.rect({10.0f, 20.0f, 30.0f, 40.0f}, Color::red());
    f.canvas.text({5.0f, 6.0f}, "Hello", {.size = 24.0f, .color = Color::green(), .align = TextAlign::Right});
    f.canvas.rect({0.0f, 0.0f, 1.0f, 1.0f}, Color::blue());

    const auto& items = f.canvas.items();
    REQUIRE(items.size() == 3);
    CHECK(items[0].kind == CanvasItem::Kind::Rect);
    CHECK(items[0].area == Rect{10.0f, 20.0f, 30.0f, 40.0f});
    CHECK(items[0].color == Color::red());
    CHECK(items[1].kind == CanvasItem::Kind::Text);
    CHECK(items[1].text == "Hello");
    CHECK(items[1].position == Vec2{5.0f, 6.0f});
    CHECK(items[1].size == 24.0f);
    CHECK(items[1].align == TextAlign::Right);
    CHECK(items[1].face == FontFace::builtIn()); // no font given: the font of the engine
    CHECK(items[2].kind == CanvasItem::Kind::Rect);

    f.canvas.clear();
    CHECK(f.canvas.items().empty());
}

TEST_CASE("things that could not be seen are not kept: no size, no colour, no letters, numbers that are not numbers")
{
    Fixture f;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    f.canvas.rect({0, 0, 0, 10}, Color::white());
    f.canvas.rect({0, 0, 10, -5}, Color::white());
    f.canvas.rect({nan, 0, 10, 10}, Color::white());
    f.canvas.rect({0, 0, 10, 10}, Color{1.0f, 1.0f, 1.0f, 0.0f}); // fully see-through
    f.canvas.text({0, 0}, "", {});
    f.canvas.text({0, 0}, static_cast<const char*>(nullptr), {});
    f.canvas.text({0, 0}, "x", {.size = 0.0f});
    f.canvas.text({0, 0}, "x", {.size = -3.0f});
    f.canvas.text({nan, 0}, "x", {});
    f.canvas.text({0, 0}, "x", {.color = Color{1.0f, 1.0f, 1.0f, 0.0f}});
    CHECK(f.canvas.items().empty());
    CHECK(f.canvas.droppedItems() == 0); // not kept, but not "dropped for lack of room" either
}

TEST_CASE("more things than the budget are dropped and counted, and a new frame starts again")
{
    Fixture f;
    for (size_t i = 0; i < CanvasImpl::maxItems + 5; ++i) f.canvas.rect({0, 0, 1, 1}, Color::white());
    f.canvas.text({0, 0}, "late", {});
    CHECK(f.canvas.items().size() == CanvasImpl::maxItems);
    CHECK(f.canvas.droppedItems() == 6);

    f.canvas.clear();
    CHECK(f.canvas.droppedItems() == 0);
    f.canvas.rect({0, 0, 1, 1}, Color::white());
    CHECK(f.canvas.items().size() == 1);
}

TEST_CASE("text is written in the font that was asked for, and a font that was released or never loaded gives the engine's font")
{
    Fixture f;
    const FontHandle font = f.assets.loadFont(fontFile.c_str());
    REQUIRE(font.valid());
    f.canvas.text({0, 0}, "mine", {.font = font});
    f.canvas.text({0, 0}, "other", {.font = FontHandle{77, 1}}); // not a font of these assets
    REQUIRE(f.canvas.items().size() == 2);
    const auto loaded = f.canvas.items()[0].face;
    CHECK(loaded != FontFace::builtIn());
    CHECK(f.canvas.items()[1].face == FontFace::builtIn());

    // A font released after the text was written still draws that text: the text holds the font.
    REQUIRE(f.assets.release(font));
    CHECK(f.canvas.items()[0].face == loaded);
    CHECK(loaded->data() != nullptr);
    f.canvas.text({0, 0}, "after", {.font = font});
    CHECK(f.canvas.items()[2].face == FontFace::builtIn());
}

TEST_CASE("measuring text gives its width and height in screen units, line by line")
{
    Fixture f;
    f.canvas.setScreen({800.0f, 600.0f}, 1.0f);
    const Size one = f.canvas.measure("abcd", {.size = 20.0f});
    CHECK(one.width > 20.0f);
    CHECK(one.height >= 20.0f);
    CHECK(f.canvas.measure("abcdabcd", {.size = 20.0f}).width == doctest::Approx(one.width * 2.0f));
    CHECK(f.canvas.measure("abcd", {.size = 40.0f}).width > one.width * 1.8f);

    const Size two = f.canvas.measure("abcd\nab", {.size = 20.0f});
    CHECK(two.width == doctest::Approx(one.width));            // the widest line
    CHECK(two.height == doctest::Approx(one.height * 2.0f));   // two lines

    CHECK(f.canvas.measure("", {}) == Size{});
    CHECK(f.canvas.measure(static_cast<const char*>(nullptr), {}) == Size{});
    CHECK(f.canvas.measure("x", {.size = 0.0f}) == Size{});
}

TEST_CASE("a finer screen measures the same text the same size: letters are sharper, not smaller")
{
    Fixture f;
    f.canvas.setScreen({800.0f, 600.0f}, 1.0f);
    const Size ordinary = f.canvas.measure("Collected 12 of 40", {.size = 24.0f});
    f.canvas.setScreen({800.0f, 600.0f}, 2.0f);
    const Size fine = f.canvas.measure("Collected 12 of 40", {.size = 24.0f});
    CHECK(fine.width == doctest::Approx(ordinary.width).epsilon(0.05));
    CHECK(fine.height == doctest::Approx(ordinary.height).epsilon(0.05));
}
