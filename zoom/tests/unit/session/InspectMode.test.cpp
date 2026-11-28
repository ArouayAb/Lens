// Tests of the inspect modes: their names, the order from the cheapest, and that a name found in a request gives back the mode (and a wrong one gives nothing).
#include <doctest/doctest.h>

#include <algorithm>
#include "zoom/server/session/InspectMode.hpp"

using namespace Zoom;

TEST_CASE("the modes are Armed, Watch and Deep, from the cheapest up, and Off is not one of them")
{
    const std::vector<InspectMode> expected = {InspectMode::Armed, InspectMode::Watch, InspectMode::Deep};
    CHECK(allInspectModes() == expected);
    CHECK(std::string(inspectModeName(InspectMode::Armed)) == "Armed");
    CHECK(std::string(inspectModeName(InspectMode::Watch)) == "Watch");
    CHECK(std::string(inspectModeName(InspectMode::Deep)) == "Deep");
    CHECK_FALSE(inspectModeFromName("Off").has_value()); // Off is a build without the inspector: nobody connected can choose it
}

TEST_CASE("a name gives back its mode, for every mode, and anything else gives nothing")
{
    for (const InspectMode mode : allInspectModes()) {
        const auto found = inspectModeFromName(inspectModeName(mode));
        REQUIRE(found.has_value());
        CHECK(*found == mode);
    }
    for (const char* wrong : {"", "armed", "ARMED", "Armed ", "Wat", "Deeper", "0"}) CHECK_FALSE(inspectModeFromName(wrong).has_value());
}
