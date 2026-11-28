// Tests of InputImpl: the keyboard and mouse state of one engine.
#include <doctest/doctest.h>

#include <limits>
#include "platform/input/InputImpl.hpp"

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

TEST_CASE("a gamepad is connected when it says so or sends something, and letting go of everything when it is pulled out")
{
    InputImpl input;
    CHECK_FALSE(input.gamepadConnected(0));
    CHECK(input.gamepadCount() == 0);

    input.gamepadEvent(0, true);
    CHECK(input.gamepadConnected(0));
    CHECK(input.gamepadCount() == 1);

    input.gamepadButtonEvent(2, GamepadButton::A, true); // a pad that sends events is there
    CHECK(input.gamepadConnected(2));
    CHECK(input.gamepadCount() == 2);

    input.gamepadButtonEvent(0, GamepadButton::B, true);
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, 1.0f);
    input.newFrame();
    input.gamepadEvent(0, false);
    CHECK_FALSE(input.gamepadConnected(0));
    CHECK_FALSE(input.isDown(GamepadButton::B, 0));
    CHECK(input.wasReleased(GamepadButton::B, 0)); // the pad let go of it
    CHECK(input.axis(GamepadAxis::LeftX, 0) == 0.0f);
}

TEST_CASE("gamepad buttons are pressed for one frame, held while down, and each pad has its own")
{
    InputImpl input;
    input.gamepadButtonEvent(0, GamepadButton::A, true);
    CHECK(input.isDown(GamepadButton::A, 0));
    CHECK(input.wasPressed(GamepadButton::A, 0));
    CHECK_FALSE(input.isDown(GamepadButton::A, 1));

    input.newFrame();
    input.gamepadButtonEvent(0, GamepadButton::A, true); // still held: not a new press
    CHECK(input.isDown(GamepadButton::A, 0));
    CHECK_FALSE(input.wasPressed(GamepadButton::A, 0));

    input.gamepadButtonEvent(0, GamepadButton::A, false);
    CHECK(input.wasReleased(GamepadButton::A, 0));
    input.newFrame();
    CHECK_FALSE(input.wasReleased(GamepadButton::A, 0));
}

TEST_CASE("a stick has a dead zone in the middle, and the rest of its way is stretched so it still reaches 1")
{
    InputImpl input;
    input.setGamepadDeadZone(0.2f);
    input.gamepadEvent(0, true);
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.1f);
    CHECK(input.axis(GamepadAxis::LeftX, 0) == 0.0f);           // drift
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.6f);
    CHECK(input.axis(GamepadAxis::LeftX, 0) == doctest::Approx(0.5f)); // (0.6 - 0.2) / 0.8
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, -1.0f);
    CHECK(input.axis(GamepadAxis::LeftX, 0) == doctest::Approx(-1.0f));
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, 5.0f);          // a number out of range is held at the end
    CHECK(input.axis(GamepadAxis::LeftX, 0) == doctest::Approx(1.0f));
    input.gamepadAxisEvent(0, GamepadAxis::LeftX, std::numeric_limits<float>::quiet_NaN());
    CHECK(input.axis(GamepadAxis::LeftX, 0) == 0.0f);
}

TEST_CASE("the dead zone is kept between 0 and below 1, and a pad that is not there has nothing")
{
    InputImpl input;
    input.setGamepadDeadZone(-1.0f);
    CHECK(input.gamepadDeadZone() == 0.0f);
    input.setGamepadDeadZone(7.0f);
    CHECK(input.gamepadDeadZone() < 1.0f);
    input.setGamepadDeadZone(std::numeric_limits<float>::quiet_NaN());
    CHECK(input.gamepadDeadZone() == 0.0f);

    CHECK_FALSE(input.gamepadConnected(-1));
    CHECK_FALSE(input.gamepadConnected(maxGamepads));
    CHECK_FALSE(input.isDown(GamepadButton::A, 99));
    CHECK(input.axis(GamepadAxis::LeftX, 99) == 0.0f);
    input.gamepadButtonEvent(99, GamepadButton::A, true); // events for pads that cannot exist are ignored
    input.gamepadAxisEvent(-3, GamepadAxis::LeftX, 1.0f);
    input.gamepadEvent(99, true);
    CHECK(input.gamepadCount() == 0);
}

TEST_CASE("the extra mouse buttons and the new keys work like the others")
{
    InputImpl input;
    input.mouseButtonEvent(MouseButton::Extra2, true);
    CHECK(input.isDown(MouseButton::Extra2));
    CHECK(input.wasPressed(MouseButton::Extra2));
    input.keyEvent(Key::KpEnter, true);
    input.keyEvent(Key::F24, true);
    input.keyEvent(Key::GraveAccent, true);
    CHECK(input.isDown(Key::KpEnter));
    CHECK(input.isDown(Key::F24));
    CHECK(input.wasPressed(Key::GraveAccent));
}
