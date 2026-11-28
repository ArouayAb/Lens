// Tests of the public API: Input. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("input events sent through the sink are seen by scripts and by the user")
{
    auto engine = makeNullEngine();
    InputSink& sink = engine->inputSink();
    sink.keyEvent(Key::W, true);
    CHECK(engine->input().isDown(Key::W));
    CHECK(engine->input().wasPressed(Key::W));

    REQUIRE(engine->beginFrame());
    engine->endFrame(); // the end of the frame clears what only lasts one frame
    CHECK(engine->input().isDown(Key::W));
    CHECK_FALSE(engine->input().wasPressed(Key::W));
}

TEST_CASE("a gamepad is seen through the sink: connected, its buttons pressed and held, and its sticks without the drift")
{
    auto engine = makeNullEngine();
    InputSink& sink = engine->inputSink();
    const Input& input = engine->input();
    CHECK(input.gamepadCount() == 0);
    CHECK_FALSE(input.gamepadConnected(0));

    sink.gamepadEvent(0, true);
    CHECK(input.gamepadConnected(0));
    CHECK(input.gamepadCount() == 1);

    sink.gamepadButtonEvent(0, GamepadButton::A, true);
    CHECK(input.isDown(GamepadButton::A, 0));
    CHECK(input.wasPressed(GamepadButton::A, 0));
    CHECK_FALSE(input.isDown(GamepadButton::A, 1)); // another pad

    sink.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.05f); // less than the dead zone of the settings (0.15 by default)
    CHECK(input.axis(GamepadAxis::LeftX, 0) == 0.0f);
    sink.gamepadAxisEvent(0, GamepadAxis::LeftX, 1.0f);
    CHECK(input.axis(GamepadAxis::LeftX, 0) == doctest::Approx(1.0f));

    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(input.isDown(GamepadButton::A, 0));
    CHECK_FALSE(input.wasPressed(GamepadButton::A, 0));

    sink.gamepadEvent(0, false); // pulled out: it lets go of everything
    CHECK_FALSE(input.gamepadConnected(0));
    CHECK_FALSE(input.isDown(GamepadButton::A, 0));
    CHECK(input.axis(GamepadAxis::LeftX, 0) == 0.0f);
}

TEST_CASE("the dead zone of the gamepad is a setting, and applying it changes what the sticks give")
{
    auto engine = makeNullEngine();
    engine->inputSink().gamepadAxisEvent(0, GamepadAxis::RightY, 0.3f);
    CHECK(engine->input().axis(GamepadAxis::RightY, 0) > 0.0f); // more than the default dead zone

    EngineSettings settings = engine->settings();
    CHECK(settings.input.gamepadDeadZone == doctest::Approx(0.15f));
    settings.input.gamepadDeadZone = 0.5f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->input().axis(GamepadAxis::RightY, 0) == 0.0f);

    settings.input.gamepadDeadZone = 0.0f;
    engine->applySettings(settings);
    CHECK(engine->input().axis(GamepadAxis::RightY, 0) == doctest::Approx(0.3f));
}

TEST_CASE("the extra mouse buttons and the keys of the number pad come through the sink")
{
    auto engine = makeNullEngine();
    engine->inputSink().mouseButtonEvent(MouseButton::Extra1, true);
    engine->inputSink().keyEvent(Key::Kp5, true);
    engine->inputSink().keyEvent(Key::F20, true);
    CHECK(engine->input().isDown(MouseButton::Extra1));
    CHECK(engine->input().wasPressed(Key::Kp5));
    CHECK(engine->input().isDown(Key::F20));
}
