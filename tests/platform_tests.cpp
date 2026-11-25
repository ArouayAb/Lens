#include <doctest/doctest.h>

#include <lens/platform/ImageIO.hpp>
#include <lens/platform/Clock.hpp>
#include <lens/platform/Input.hpp>

#include <filesystem>

using namespace Lens;
using Platform::Input;
using Platform::Key;
using Platform::MouseButton;

TEST_CASE("a key is 'pressed' only in the frame it goes down, and stays 'down' while held")
{
    Input input;

    input.newFrame();
    input.keyEvent(Key::W, true);
    CHECK(input.isDown(Key::W));
    CHECK(input.wasPressed(Key::W));

    input.newFrame(); // next frame: still held, no longer a fresh press
    CHECK(input.isDown(Key::W));
    CHECK_FALSE(input.wasPressed(Key::W));

    input.keyEvent(Key::W, true); // key repeat from the operating system is not a new press
    CHECK_FALSE(input.wasPressed(Key::W));

    input.newFrame();
    input.keyEvent(Key::W, false);
    CHECK_FALSE(input.isDown(Key::W));
    CHECK(input.wasReleased(Key::W));
}

TEST_CASE("mouse movement accumulates within a frame and the first event is not a jump")
{
    Input input;
    input.cursorEvent(500.0, 300.0); // the cursor was already somewhere when the window opened
    CHECK(input.mouseDeltaX() == 0.0);

    input.newFrame();
    input.cursorEvent(510.0, 300.0);
    input.cursorEvent(515.0, 290.0);
    CHECK(input.mouseDeltaX() == doctest::Approx(15.0));
    CHECK(input.mouseDeltaY() == doctest::Approx(-10.0));
    CHECK(input.mouseX() == doctest::Approx(515.0));

    input.newFrame();
    CHECK(input.mouseDeltaX() == 0.0);
}

TEST_CASE("mouse buttons and scrolling")
{
    Input input;
    input.newFrame();
    input.mouseButtonEvent(MouseButton::Right, true);
    input.scrollEvent(1.0);
    input.scrollEvent(0.5);
    CHECK(input.isDown(MouseButton::Right));
    CHECK(input.wasPressed(MouseButton::Right));
    CHECK_FALSE(input.isDown(MouseButton::Left));
    CHECK(input.scrollDelta() == doctest::Approx(1.5));
}

TEST_CASE("the clock reports no time for the first tick and then increasing time")
{
    Platform::Clock clock;
    CHECK(clock.tick() == 0.0);
    const double first = clock.elapsed();
    CHECK(clock.tick() >= 0.0);
    CHECK(clock.elapsed() >= first);
}

TEST_CASE("images survive a round trip through a PNG file")
{
    ImageData image = makeCheckerboard(32, 4);
    const auto path = std::filesystem::temp_directory_path() / "lens_image_roundtrip.png";

    saveImage(path, image);
    const ImageData loaded = loadImage(path);
    std::filesystem::remove(path);

    CHECK(loaded.width == 32);
    CHECK(loaded.height == 32);
    CHECK(loaded.pixels == image.pixels);
}

TEST_CASE("loading a missing image reports which file it was")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(loadImage("/definitely/not/here.png")), doctest::Contains("here.png"), std::runtime_error);
}
