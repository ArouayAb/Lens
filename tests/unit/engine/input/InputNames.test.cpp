// Tests of InputNames: what a source of input is called, for people and for files.
#include <doctest/doctest.h>

#include "engine/input/InputNames.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("every key, button, axis and mouse movement has a name in a file that finds it again, with its direction")
{
    for (size_t key = 0; key < static_cast<size_t>(Key::Count); ++key) {
        const InputSource source(static_cast<Key>(key), -1.0f);
        CHECK(sourceFromText(sourceToText(source, ActionKind::Axis)) == source);
    }
    for (size_t button = 0; button < static_cast<size_t>(MouseButton::Count); ++button) {
        const InputSource source(static_cast<MouseButton>(button));
        CHECK(sourceFromText(sourceToText(source, ActionKind::Button)) == source);
    }
    for (size_t axis = 0; axis < 3; ++axis) {
        const InputSource source(static_cast<MouseAxis>(axis), -1.0f);
        CHECK(sourceFromText(sourceToText(source, ActionKind::Axis)) == source);
    }
    for (size_t button = 0; button < static_cast<size_t>(GamepadButton::Count); ++button) {
        const InputSource source(static_cast<GamepadButton>(button));
        CHECK(sourceFromText(sourceToText(source, ActionKind::Button)) == source);
    }
    for (size_t axis = 0; axis < static_cast<size_t>(GamepadAxis::Count); ++axis) {
        for (const float scale : {1.0f, -1.0f, 0.5f, -2.25f}) {
            const InputSource source(static_cast<GamepadAxis>(axis), scale);
            CHECK(sourceFromText(sourceToText(source, ActionKind::Axis)) == source);
        }
    }
}

TEST_CASE("in a file a button has no direction, and an axis has + or - or a number")
{
    CHECK(sourceToText(Key::Space, ActionKind::Button) == "key:Space");
    CHECK(sourceToText(InputSource(Key::D, 1.0f), ActionKind::Axis) == "key:D+");
    CHECK(sourceToText(InputSource(Key::A, -1.0f), ActionKind::Axis) == "key:A-");
    CHECK(sourceToText(InputSource(GamepadAxis::LeftX, 0.5f), ActionKind::Axis) == "padaxis:LeftX*0.5");
    CHECK(sourceToText(GamepadButton::A, ActionKind::Button) == "pad:A");
    CHECK(sourceToText(MouseButton::Left, ActionKind::Button) == "mouse:Left");
    CHECK(sourceToText(InputSource(MouseAxis::MoveX, 1.0f), ActionKind::Axis) == "mouseaxis:MoveX+");
    CHECK(sourceToText(InputSource{}, ActionKind::Button) == "none");
}

TEST_CASE("a name in a file may be written in any capitalisation, and 'none' is no source")
{
    CHECK(sourceFromText("KEY:d+") == InputSource(Key::D, 1.0f));
    CHECK(sourceFromText("Pad:leftbumper") == InputSource(GamepadButton::LeftBumper));
    CHECK(sourceFromText("padaxis:lefty-") == InputSource(GamepadAxis::LeftY, -1.0f));
    const auto none = sourceFromText("none");
    REQUIRE(none.has_value());
    CHECK(none->type == InputSource::Type::None);
}

TEST_CASE("text that names nothing is no source: a missing kind, an unknown kind or name, a direction that is not one")
{
    for (const char* text : {"", "key", "key:", ":D", "key:Nonsense", "bogus:A", "mouse:Huge", "mouseaxis:MoveZ", "pad:Z", "padaxis:Nowhere",
                             "key:D++", "key:D*", "key:D*x", "key:D*1e999", "key:D+1", "key:D-3", "key: D", "pad:A:B"}) {
        INFO(text);
        CHECK_FALSE(sourceFromText(text).has_value());
    }
}

TEST_CASE("for people a source is called what a menu says")
{
    CHECK(describeSource(Key::Space) == "Space");
    CHECK(describeSource(Key::LeftShift) == "LeftShift");
    CHECK(describeSource(MouseButton::Left) == "Mouse Left");
    CHECK(describeSource(MouseButton::Extra1) == "Mouse 4");
    CHECK(describeSource(MouseAxis::MoveX) == "Mouse X");
    CHECK(describeSource(MouseAxis::Scroll) == "Mouse Wheel");
    CHECK(describeSource(GamepadButton::A) == "Pad A");
    CHECK(describeSource(GamepadButton::LeftBumper) == "Pad LB");
    CHECK(describeSource(GamepadButton::DpadUp) == "Pad D-pad Up");
    CHECK(describeSource(InputSource(GamepadAxis::LeftX, 1.0f)) == "Pad Left Stick Right");
    CHECK(describeSource(InputSource(GamepadAxis::LeftX, -1.0f)) == "Pad Left Stick Left");
    CHECK(describeSource(InputSource(GamepadAxis::LeftY, -1.0f)) == "Pad Left Stick Up");
    CHECK(describeSource(InputSource(GamepadAxis::RightY, 1.0f)) == "Pad Right Stick Down");
    CHECK(describeSource(GamepadAxis::RightTrigger) == "Pad Right Trigger");
    CHECK(describeSource(InputSource{}).empty());
}

TEST_CASE("a source that is not one of the values (a cast gone wrong) has no name and is written as none")
{
    InputSource broken;
    broken.type = InputSource::Type::Key;
    broken.code = 60000;
    CHECK(describeSource(broken).empty());
    CHECK(sourceToText(broken, ActionKind::Button) == "none");
    broken.type = InputSource::Type::GamepadAxis;
    CHECK(describeSource(broken).empty());
    CHECK(sourceToText(broken, ActionKind::Axis) == "none");
}
