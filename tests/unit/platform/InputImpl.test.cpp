// Tests of InputImpl: the keyboard and mouse state of one engine.
#include <doctest/doctest.h>

#include "platform/InputImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a key is 'pressed' only in the frame it goes down, and stays 'down' while held")
{
    InputImpl input;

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
    InputImpl input;
    input.cursorEvent(500.0, 300.0); // the cursor was already somewhere when the window opened
    CHECK(input.mouseDelta().x == 0.0f);

    input.newFrame();
    input.cursorEvent(510.0, 300.0);
    input.cursorEvent(515.0, 290.0);
    CHECK(input.mouseDelta().x == doctest::Approx(15.0f));
    CHECK(input.mouseDelta().y == doctest::Approx(-10.0f));
    CHECK(input.mousePosition().x == doctest::Approx(515.0f));

    input.newFrame();
    CHECK(input.mouseDelta().x == 0.0f);
}

TEST_CASE("mouse buttons and scrolling")
{
    InputImpl input;
    input.newFrame();
    input.mouseButtonEvent(MouseButton::Right, true);
    input.scrollEvent(1.0);
    input.scrollEvent(0.5);
    CHECK(input.isDown(MouseButton::Right));
    CHECK(input.wasPressed(MouseButton::Right));
    CHECK_FALSE(input.isDown(MouseButton::Left));
    CHECK(input.scrollDelta() == doctest::Approx(1.5f));
}
