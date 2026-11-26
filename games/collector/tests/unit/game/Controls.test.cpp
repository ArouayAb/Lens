// Tests of Controls: what the player can do in Collector, and the keys and gamepad inputs that do it.
#include <doctest/doctest.h>

#include <string>
#include "game/Controls.hpp"
#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("the actions of Collector are defined once, with the keys and the gamepad that do them")
{
    auto engine = makeEngine();
    Lens::Actions& actions = engine->actions();
    const Controls controls = defineControls(actions);
    REQUIRE(controls.moveX.valid());
    REQUIRE(controls.moveY.valid());
    REQUIRE(controls.restart.valid());
    REQUIRE(controls.quit.valid());
    CHECK(actions.count() == 4);

    const Controls again = defineControls(actions); // the same handles, nothing added
    CHECK(again.moveX == controls.moveX);
    CHECK(actions.count() == 4);

    CHECK(std::string(actions.name(controls.moveX)) == "move_x");
    CHECK(actions.kind(controls.moveX) == Lens::ActionKind::Axis);
    CHECK(actions.kind(controls.restart) == Lens::ActionKind::Button);
}

TEST_CASE("the keys and the pad: W A S D and the arrows, the left stick and the d-pad, R and Y, Escape and Back")
{
    auto engine = makeEngine();
    const Controls controls = defineControls(engine->actions());
    Lens::InputSink& sink = engine->inputSink();
    const Lens::Actions& actions = engine->actions();

    sink.keyEvent(Lens::Key::Left, true);
    runFrames(*engine, 1);
    CHECK(actions.value(controls.moveX) == -1.0f);
    sink.keyEvent(Lens::Key::Left, false);
    sink.keyEvent(Lens::Key::W, true);
    runFrames(*engine, 1);
    CHECK(actions.value(controls.moveY) == -1.0f); // away from the camera
    sink.keyEvent(Lens::Key::W, false);

    sink.gamepadButtonEvent(0, Lens::GamepadButton::DpadDown, true);
    runFrames(*engine, 1);
    CHECK(actions.value(controls.moveY) == 1.0f);
    sink.gamepadButtonEvent(0, Lens::GamepadButton::DpadDown, false);

    sink.gamepadButtonEvent(1, Lens::GamepadButton::Y, true);
    sink.gamepadButtonEvent(0, Lens::GamepadButton::Back, true);
    sink.keyEvent(Lens::Key::Escape, true);
    REQUIRE(engine->beginFrame());
    CHECK(actions.wasPressed(controls.restart));
    CHECK(actions.wasPressed(controls.quit));
}

TEST_CASE("the controls have the descriptions and the binding names a menu or the list of controls shows")
{
    auto engine = makeEngine();
    static_cast<void>(defineControls(engine->actions()));
    CHECK(std::string(engine->actions().bindingName(engine->actions().find("restart"), 0)) == "R");
    CHECK(std::string(engine->actions().bindingName(engine->actions().find("restart"), 1)) == "Pad Y");
    CHECK(std::string(engine->actions().bindingName(engine->actions().find("quit"), 0)) == "Escape");
    CHECK(std::string(engine->actions().description(engine->actions().find("move_x"))) == "move left and right");
}
