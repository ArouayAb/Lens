// Tests of ActionsImpl: the actions of a game, the bindings that make them happen, rebinding, and what is saved.
#include <doctest/doctest.h>

#include <limits>
#include <nlohmann/json.hpp>
#include <lens/Api.hpp>
#include "engine/input/ActionsImpl.hpp"
#include "util/diagnostics/Errors.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // The input and the actions, and a way to move a frame along as the engine does: events come in, the actions are worked out at the start of the
    // frame (update), the game asks, and the end of the frame forgets what lasted one frame (newFrame).
    struct Fixture {
        InputImpl input;
        ActionsImpl actions{input};

        void frame()
        {
            actions.update();
        }
        void endFrame()
        {
            input.newFrame();
        }
        // One whole frame with what has come in.
        void pass()
        {
            frame();
            endFrame();
        }
    };

} // namespace

TEST_CASE("an action has a name, a kind and a description, and is found again by name, defining it again gives the same handle")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    REQUIRE(jump.valid());
    CHECK(f.actions.count() == 1);
    CHECK(f.actions.at(0) == jump);
    CHECK_FALSE(f.actions.at(1).valid());
    CHECK(f.actions.find("jump") == jump);
    CHECK_FALSE(f.actions.find("fly").valid());
    CHECK(std::string(f.actions.name(jump)) == "jump");
    CHECK(std::string(f.actions.description(jump)) == "Jump");
    CHECK(f.actions.kind(jump) == ActionKind::Button);

    const ActionHandle again = f.actions.define("jump", ActionKind::Button, "Something else", {Key::Enter});
    CHECK(again == jump);                                            // the first definition stays
    CHECK(f.actions.count() == 1);
    CHECK(std::string(f.actions.description(jump)) == "Jump");
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::Space));
}

TEST_CASE("an action needs a name, a list that is there, and the same kind as when it was defined, the reason is told")
{
    Fixture f;
    f.actions.define("move", ActionKind::Axis, "Move", {Key::D});
    setLastError("");
    CHECK_FALSE(f.actions.define("", ActionKind::Button, "x", {Key::A}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
    setLastError("");
    CHECK_FALSE(f.actions.define("move", ActionKind::Button, "x", {Key::A}).valid());
    CHECK(std::string(lastError()).find("other kind") != std::string::npos);
    setLastError("");
    CHECK_FALSE(f.actions.define("bad", ActionKind::Button, "x", nullptr, 3).valid());
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK(f.actions.define("none", ActionKind::Button, nullptr, nullptr, 0).valid()); // no bindings, no description: fine
    CHECK(f.actions.count() == 2);
}

TEST_CASE("a handle that finds nothing is an action that is never pressed, with no name and no bindings")
{
    Fixture f;
    const ActionHandle none{};
    const ActionHandle outside{7, 1};
    for (const ActionHandle handle : {none, outside}) {
        CHECK_FALSE(f.actions.isDown(handle));
        CHECK_FALSE(f.actions.wasPressed(handle));
        CHECK_FALSE(f.actions.wasReleased(handle));
        CHECK(f.actions.value(handle) == 0.0f);
        CHECK(std::string(f.actions.name(handle)).empty());
        CHECK(f.actions.bindingCount(handle) == 0);
        CHECK(f.actions.binding(handle, 0).type == InputSource::Type::None);
        CHECK(std::string(f.actions.bindingName(handle, 0)).empty());
        CHECK_FALSE(f.actions.setBindings(handle, nullptr, 0));
        CHECK_FALSE(f.actions.resetBindings(handle));
        CHECK_FALSE(f.actions.startRebind(handle, 0));
    }
    CHECK_FALSE(f.actions.rebinding());
}

TEST_CASE("a button is pressed in the frame its key goes down, held while it stays down, and released in the frame it comes up")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});

    f.pass();
    CHECK_FALSE(f.actions.isDown(jump));

    f.input.keyEvent(Key::Space, true);
    f.frame();
    CHECK(f.actions.isDown(jump));
    CHECK(f.actions.wasPressed(jump));
    CHECK(f.actions.value(jump) == 1.0f);
    f.endFrame();

    f.frame(); // still held
    CHECK(f.actions.isDown(jump));
    CHECK_FALSE(f.actions.wasPressed(jump));
    f.endFrame();

    f.input.keyEvent(Key::Space, false);
    f.frame();
    CHECK_FALSE(f.actions.isDown(jump));
    CHECK(f.actions.wasReleased(jump));
    CHECK(f.actions.value(jump) == 0.0f);
    f.endFrame();

    f.frame();
    CHECK_FALSE(f.actions.wasReleased(jump));
}

TEST_CASE("a key that goes down and up inside one frame is still pressed and released, and is not held")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    f.input.keyEvent(Key::Space, true);
    f.input.keyEvent(Key::Space, false);
    f.frame();
    CHECK(f.actions.wasPressed(jump));
    CHECK(f.actions.wasReleased(jump));
    CHECK_FALSE(f.actions.isDown(jump));
}

TEST_CASE("the state is the one worked out at the start of the frame: events that come after it are for the next frame")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    f.frame();
    f.input.keyEvent(Key::Space, true); // after the start of the frame
    CHECK_FALSE(f.actions.isDown(jump));
    f.endFrame();
    f.frame();
    CHECK(f.actions.isDown(jump));
}

TEST_CASE("any binding does a button: a key, a mouse button, a button on any gamepad")
{
    Fixture f;
    const ActionHandle fire = f.actions.define("fire", ActionKind::Button, "Fire", {Key::F, MouseButton::Left, GamepadButton::A});

    f.input.mouseButtonEvent(MouseButton::Left, true);
    f.frame();
    CHECK(f.actions.isDown(fire));
    f.input.mouseButtonEvent(MouseButton::Left, false);
    f.endFrame();

    f.input.gamepadButtonEvent(2, GamepadButton::A, true); // the third pad
    f.frame();
    CHECK(f.actions.isDown(fire));
    CHECK(f.actions.wasPressed(fire));
    f.input.gamepadButtonEvent(2, GamepadButton::A, false);
    f.endFrame();

    f.pass();
    CHECK_FALSE(f.actions.isDown(fire));

    f.input.keyEvent(Key::F, true);
    f.input.gamepadButtonEvent(0, GamepadButton::A, true); // two at once: still one press
    f.frame();
    CHECK(f.actions.isDown(fire));
    CHECK(f.actions.value(fire) == 1.0f);
}

TEST_CASE("an axis adds up its keys, buttons and sticks, and opposite keys cancel")
{
    Fixture f;
    const ActionHandle moveX = f.actions.define("move_x", ActionKind::Axis, "Move",
                                                {{Key::D, +1.0f}, {Key::A, -1.0f}, {GamepadAxis::LeftX, +1.0f}, {GamepadButton::DpadLeft, -1.0f}});
    f.pass();
    CHECK(f.actions.value(moveX) == 0.0f);

    f.input.keyEvent(Key::D, true);
    f.frame();
    CHECK(f.actions.value(moveX) == 1.0f);
    CHECK(f.actions.isDown(moveX));
    CHECK(f.actions.wasPressed(moveX));
    f.endFrame();

    f.input.keyEvent(Key::A, true); // both ways
    f.frame();
    CHECK(f.actions.value(moveX) == 0.0f);
    CHECK_FALSE(f.actions.isDown(moveX));
    CHECK(f.actions.wasReleased(moveX));
    f.endFrame();

    f.input.keyEvent(Key::D, false);
    f.input.gamepadButtonEvent(1, GamepadButton::DpadLeft, true);
    f.frame();
    CHECK(f.actions.value(moveX) == -1.0f); // the key and the d-pad, both left: not -2
}

TEST_CASE("a stick gives its value after the dead zone, from the pad that is moved the most, and an axis is down from half way")
{
    Fixture f;
    f.input.setGamepadDeadZone(0.0f);
    const ActionHandle look = f.actions.define("look_x", ActionKind::Axis, "Look", {{GamepadAxis::RightX, +1.0f}});
    f.input.gamepadAxisEvent(0, GamepadAxis::RightX, 0.3f);
    f.input.gamepadAxisEvent(1, GamepadAxis::RightX, -0.8f);
    f.frame();
    CHECK(f.actions.value(look) == doctest::Approx(-0.8f));
    CHECK(f.actions.isDown(look));
    f.endFrame();

    f.input.gamepadAxisEvent(1, GamepadAxis::RightX, 0.0f);
    f.frame();
    CHECK(f.actions.value(look) == doctest::Approx(0.3f));
    CHECK_FALSE(f.actions.isDown(look));
}

TEST_CASE("the stick's dead zone is the one of the input: a drifting stick does nothing")
{
    Fixture f;
    f.input.setGamepadDeadZone(0.25f);
    const ActionHandle moveX = f.actions.define("move_x", ActionKind::Axis, "Move", {{GamepadAxis::LeftX, +1.0f}});
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.2f);
    f.frame();
    CHECK(f.actions.value(moveX) == 0.0f);
}

TEST_CASE("the mouse moves what it is bound to by its sensitivity, and not by more than the player moved it, the wheel too")
{
    Fixture f;
    const ActionHandle lookX = f.actions.define("look_x", ActionKind::Axis, "Look", {{MouseAxis::MoveX, 1.0f}});
    const ActionHandle lookY = f.actions.define("look_y", ActionKind::Axis, "Look", {{MouseAxis::MoveY, 1.0f}});
    const ActionHandle zoom = f.actions.define("zoom", ActionKind::Axis, "Zoom", {{MouseAxis::Scroll, 1.0f}});

    f.input.cursorEvent(100.0, 100.0);
    f.endFrame();
    f.input.cursorEvent(110.0, 96.0);
    f.input.scrollEvent(2.0);
    f.frame();
    CHECK(f.actions.value(lookX) == doctest::Approx(10.0f));  // not held at 1: a mouse move is a distance
    CHECK(f.actions.value(lookY) == doctest::Approx(-4.0f));
    CHECK(f.actions.value(zoom) == doctest::Approx(2.0f));
    f.endFrame();

    f.actions.setMouse(0.5f, false);
    f.input.cursorEvent(120.0, 96.0);
    f.frame();
    CHECK(f.actions.value(lookX) == doctest::Approx(5.0f));
    f.endFrame();

    f.actions.setMouse(1.0f, true); // inverted: up is down
    f.input.cursorEvent(120.0, 90.0);
    f.frame();
    CHECK(f.actions.value(lookY) == doctest::Approx(6.0f)); // moved 6 up: -6, turned over
    CHECK(f.actions.value(lookX) == 0.0f);
}

TEST_CASE("a button can be bound to a trigger or to the wheel, and is down from half way")
{
    Fixture f;
    const ActionHandle brake = f.actions.define("brake", ActionKind::Button, "Brake", {GamepadAxis::LeftTrigger});
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftTrigger, 0.3f);
    f.frame();
    CHECK_FALSE(f.actions.isDown(brake));
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftTrigger, 0.9f);
    f.frame();
    CHECK(f.actions.isDown(brake));
    CHECK(f.actions.wasPressed(brake));
}

TEST_CASE("two axes make a direction that is not longer than 1, and a short one is left as it is")
{
    Fixture f;
    f.input.setGamepadDeadZone(0.0f);
    const ActionHandle x = f.actions.define("x", ActionKind::Axis, "x", {{Key::D, 1.0f}, {GamepadAxis::LeftX, 1.0f}});
    const ActionHandle y = f.actions.define("y", ActionKind::Axis, "y", {{Key::S, 1.0f}, {GamepadAxis::LeftY, 1.0f}});
    f.input.keyEvent(Key::D, true);
    f.input.keyEvent(Key::S, true);
    f.frame();
    CHECK(length(f.actions.vector(x, y)) == doctest::Approx(1.0f)); // the diagonal is not faster
    f.input.keyEvent(Key::D, false);
    f.input.keyEvent(Key::S, false);
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.3f);
    f.frame();
    CHECK(f.actions.vector(x, y).x == doctest::Approx(0.3f)); // a small push is a small movement
}

TEST_CASE("the bindings can be read, given new ones and put back, a button's bindings have a direction of 1")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space, GamepadButton::A});
    CHECK(f.actions.bindingCount(jump) == 2);
    CHECK(f.actions.binding(jump, 1) == InputSource(GamepadButton::A));
    CHECK(f.actions.binding(jump, 2).type == InputSource::Type::None);
    CHECK(std::string(f.actions.bindingName(jump, 0)) == "Space");
    CHECK(std::string(f.actions.bindingName(jump, 1)) == "Pad A");
    CHECK(std::string(f.actions.bindingName(jump, 2)).empty());

    const InputSource mine[] = {InputSource(Key::J, -3.0f)};
    CHECK(f.actions.setBindings(jump, mine, 1));
    CHECK(f.actions.bindingCount(jump) == 1);
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::J, 1.0f)); // the direction of a button's binding means nothing
    f.input.keyEvent(Key::J, true);
    f.frame();
    CHECK(f.actions.isDown(jump));
    f.input.keyEvent(Key::J, false);
    f.frame();

    CHECK(f.actions.resetBindings(jump));
    CHECK(f.actions.bindingCount(jump) == 2);
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::Space));

    CHECK_FALSE(f.actions.setBindings(jump, nullptr, 2)); // a list that is not there
    CHECK(f.actions.setBindings(jump, nullptr, 0));       // no bindings at all is a choice
    CHECK(f.actions.bindingCount(jump) == 0);
}

TEST_CASE("rebinding: the next key pressed takes the place of the slot, and that press is not seen by the game")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space, GamepadButton::A});
    const ActionHandle other = f.actions.define("other", ActionKind::Button, "Other", {Key::K});
    f.pass();

    REQUIRE(f.actions.startRebind(jump, 0));
    CHECK(f.actions.rebinding());
    f.pass(); // nothing pressed: it keeps waiting
    CHECK(f.actions.rebinding());

    f.input.keyEvent(Key::K, true); // the key another action has: it is the answer, and does not press that action
    f.frame();
    CHECK_FALSE(f.actions.rebinding());
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::K));
    CHECK(f.actions.binding(jump, 1) == InputSource(GamepadButton::A)); // the other slot did not change
    CHECK_FALSE(f.actions.wasPressed(jump));
    CHECK_FALSE(f.actions.wasPressed(other));
    f.endFrame();

    f.frame(); // K is still held: now it is a held key
    CHECK(f.actions.isDown(jump));
    CHECK_FALSE(f.actions.wasPressed(jump));
}

TEST_CASE("rebinding takes a mouse button or a gamepad button as well, and a slot past the last adds one")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});

    f.actions.startRebind(jump, 5);
    f.input.mouseButtonEvent(MouseButton::Right, true);
    f.frame();
    REQUIRE(f.actions.bindingCount(jump) == 2);
    CHECK(f.actions.binding(jump, 1) == InputSource(MouseButton::Right));
    f.endFrame();

    f.actions.startRebind(jump, 0);
    f.input.gamepadButtonEvent(3, GamepadButton::X, true);
    f.frame();
    CHECK(f.actions.binding(jump, 0) == InputSource(GamepadButton::X));
}

TEST_CASE("Escape in a rebinding says no: nothing changes and nothing is pressed")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    f.actions.startRebind(jump, 0);
    f.input.keyEvent(Key::Escape, true);
    f.frame();
    CHECK_FALSE(f.actions.rebinding());
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::Space));
    CHECK(f.actions.bindingCount(jump) == 1);

    f.actions.startRebind(jump, 0);
    f.actions.cancelRebind();
    CHECK_FALSE(f.actions.rebinding());
}

TEST_CASE("rebinding an axis keeps the direction of the slot for a key, and for a stick the way it is pushed decides")
{
    Fixture f;
    const ActionHandle moveX = f.actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});

    f.actions.startRebind(moveX, 1); // the slot for left
    f.input.keyEvent(Key::J, true);
    f.frame();
    CHECK(f.actions.binding(moveX, 1) == InputSource(Key::J, -1.0f)); // still left
    f.endFrame();
    f.input.keyEvent(Key::J, false);

    // The slot for right, answered by a stick pushed left: pushing left must move right, so the stick's scale is -1.
    f.actions.startRebind(moveX, 0);
    f.pass(); // the stick is at rest
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, -1.0f);
    f.frame();
    CHECK(f.actions.binding(moveX, 0) == InputSource(GamepadAxis::LeftX, -1.0f));
    f.endFrame();
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.0f);

    // The slot for left, answered by the stick pushed left: it is left, so the stick's scale is +1.
    f.actions.startRebind(moveX, 1);
    f.pass();
    f.input.gamepadAxisEvent(0, GamepadAxis::RightX, -0.9f);
    f.frame();
    CHECK(f.actions.binding(moveX, 1) == InputSource(GamepadAxis::RightX, +1.0f));
}

TEST_CASE("a stick that is held when a rebinding starts is not its answer until it has been let go")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 1.0f); // held
    f.actions.startRebind(jump, 0);
    f.pass();
    CHECK(f.actions.rebinding()); // still waiting, in spite of the stick

    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.0f); // let go...
    f.pass();
    CHECK(f.actions.rebinding());
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.4f); // ...a small push is not enough...
    f.pass();
    CHECK(f.actions.rebinding());
    f.input.gamepadAxisEvent(0, GamepadAxis::LeftX, 0.95f); // ...a big one is
    f.frame();
    CHECK_FALSE(f.actions.rebinding());
    CHECK(f.actions.binding(jump, 0).type == InputSource::Type::GamepadAxis);
    CHECK(f.actions.binding(jump, 0).scale == 1.0f); // a button's binding has no direction
}

TEST_CASE("the revision goes up when actions or bindings change, and only then")
{
    Fixture f;
    const uint64_t start = f.actions.revision();
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    const uint64_t defined = f.actions.revision();
    CHECK(defined > start);
    f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space}); // nothing new
    f.pass();
    CHECK(f.actions.revision() == defined);
    f.actions.resetBindings(jump);
    CHECK(f.actions.revision() > defined);
}

TEST_CASE("the list of controls says the keys of each action and what it does")
{
    Fixture f;
    f.actions.define("move_x", ActionKind::Axis, "move sideways", {{Key::D, +1.0f}, {Key::Right, +1.0f}, {Key::A, -1.0f}, {Key::Left, -1.0f}});
    f.actions.define("restart", ActionKind::Button, "new round", {Key::R, GamepadButton::Y, MouseButton::Left});
    f.actions.define("aim", ActionKind::Axis, "aim", {{GamepadAxis::RightX, +1.0f}, {MouseAxis::MoveX, +1.0f}, {GamepadAxis::LeftX, +1.0f}});
    f.actions.define("quiet", ActionKind::Button, "", {Key::Q});                // no description: not listed
    f.actions.define("unbound", ActionKind::Button, "unbound", nullptr, 0);   // nothing to press: not listed

    const std::vector<ControlHintEntry> hints = f.actions.controlHints();
    REQUIRE(hints.size() == 3);
    CHECK(hints[0].keys == "A D");                     // one key for each way
    CHECK(hints[0].description == "move sideways");
    CHECK(hints[1].keys == "R / Pad Y");               // the first two alternatives
    CHECK(hints[1].description == "new round");
    CHECK(hints[2].keys == "Pad Right Stick Right / Mouse X"); // no keys: the first two bindings
}

TEST_CASE("the bindings that differ from the defaults are written, and nothing else")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    const ActionHandle moveX = f.actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});
    CHECK(f.actions.overrides().empty()); // nothing changed: nothing to write

    const InputSource mine[] = {InputSource(Key::J), InputSource(GamepadButton::B)};
    f.actions.setBindings(jump, mine, 2);
    const nlohmann::json written = f.actions.overrides();
    CHECK(written.size() == 1);
    REQUIRE(written.contains("jump"));
    CHECK(written["jump"] == nlohmann::json::array({"key:J", "pad:B"}));

    const InputSource sticks[] = {InputSource(GamepadAxis::LeftX, +1.0f), InputSource(Key::A, -1.0f)};
    f.actions.setBindings(moveX, sticks, 2);
    CHECK(f.actions.overrides()["move_x"] == nlohmann::json::array({"padaxis:LeftX+", "key:A-"}));

    f.actions.resetBindings(jump);
    f.actions.resetBindings(moveX);
    CHECK(f.actions.overrides().empty()); // back to the defaults: written no more
}

TEST_CASE("bindings read from a file go to the actions that exist, and wait for the ones that do not")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});

    f.actions.applyOverrides(nlohmann::json::parse(R"({ "jump": ["key:J", "pad:B"], "later": ["key:L", "padaxis:LeftX-"] })"));
    CHECK(f.actions.bindingCount(jump) == 2);
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::J));
    CHECK(f.actions.binding(jump, 1) == InputSource(GamepadButton::B));

    // The action the file named is defined later: it starts with what the player chose, not with the game's defaults.
    const ActionHandle later = f.actions.define("later", ActionKind::Axis, "Later", {{Key::Z, +1.0f}});
    REQUIRE(f.actions.bindingCount(later) == 2);
    CHECK(f.actions.binding(later, 0) == InputSource(Key::L, 1.0f));
    CHECK(f.actions.binding(later, 1) == InputSource(GamepadAxis::LeftX, -1.0f));

    // As a button the same file gives bindings with no direction.
    Fixture g;
    g.actions.applyOverrides(nlohmann::json::parse(R"({ "fire": ["padaxis:RightTrigger-"] })"));
    const ActionHandle fire = g.actions.define("fire", ActionKind::Button, "Fire", {Key::F});
    CHECK(g.actions.binding(fire, 0) == InputSource(GamepadAxis::RightTrigger, 1.0f));
}

TEST_CASE("bindings that wait for an action to be defined are written back, so a game that does not have the action yet does not lose them")
{
    Fixture f;
    f.actions.applyOverrides(nlohmann::json::parse(R"({ "future": ["key:F", "pad:X"] })"));
    const nlohmann::json written = f.actions.overrides();
    REQUIRE(written.contains("future"));
    CHECK(written["future"].size() == 2);
}

TEST_CASE("bindings that make no sense are skipped: text that names nothing, entries that are not lists, a file that is not an object")
{
    Fixture f;
    const ActionHandle jump = f.actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    f.actions.applyOverrides(nlohmann::json::parse(R"({ "jump": ["key:Nonsense", 3, "key:J", null, "bogus"], "move": "key:A", "list": 5 })"));
    REQUIRE(f.actions.bindingCount(jump) == 1);
    CHECK(f.actions.binding(jump, 0) == InputSource(Key::J)); // what could be read

    f.actions.applyOverrides(nlohmann::json::parse("[1, 2]"));
    f.actions.applyOverrides(nlohmann::json::parse("\"jump\""));
    CHECK(f.actions.bindingCount(jump) == 1); // not objects: nothing happens

    f.actions.applyOverrides(nlohmann::json::parse(R"({ "jump": [] })")); // an empty list is the player's choice: no bindings
    CHECK(f.actions.bindingCount(jump) == 0);
}
