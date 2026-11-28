// Tests of ControlHints: the list of a game's controls, written for the title bar and the overlay.
#include <doctest/doctest.h>

#include "engine/input/ControlHints.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a control is written as its keys in brackets and what it does")
{
    CHECK(formatControl({"W A S D", "move"}) == "[W A S D] move");
    CHECK(formatControl({"F5", "save settings"}) == "[F5] save settings");
}

TEST_CASE("the window title gets the controls appended, and nothing without controls")
{
    CHECK(controlsTitleSuffix({}).empty());
    const std::vector<ControlHintEntry> entries{{"F3", "overlay"}, {"R", "new round"}};
    CHECK(controlsTitleSuffix(entries) == "  |  [F3] overlay  [R] new round");
}
