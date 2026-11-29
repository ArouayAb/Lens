// Tests of the floating check: a prop whose lowest point is more than 5 cm above the ground it was placed on floats, the worst first; resting, sunk and in-tolerance props do not.
#include <doctest/doctest.h>

#include "FloatingCheck.hpp"

using namespace Bench;

TEST_CASE("a prop that rests on the ground, within the tolerance or sunk into it, does not float")
{
    const std::vector<PlacedProp> props = {{"on the ground", 1.0f, 1.0f}, {"just within", 1.0f, 1.049f}, {"sunk", 1.0f, 0.7f}, {"exactly at the limit", 2.0f, 2.05f}};
    CHECK(findFloating(props).empty());
}

TEST_CASE("a prop above the tolerance floats, and the one that floats most comes first")
{
    const std::vector<PlacedProp> props = {{"low", 0.0f, 0.2f}, {"fine", 0.0f, 0.0f}, {"high", 0.0f, 1.5f}, {"medium", 3.0f, 3.5f}};
    const std::vector<FloatingProp> floating = findFloating(props);
    REQUIRE(floating.size() == 3);
    CHECK(floating[0].name == "high");
    CHECK(floating[0].height == doctest::Approx(1.5f));
    CHECK(floating[1].name == "medium");
    CHECK(floating[2].name == "low");
}

TEST_CASE("the tolerance can be given, and no props is no problem")
{
    CHECK(findFloating({}).empty());
    CHECK(findFloating({{"a", 0.0f, 0.2f}}, 0.5f).empty());
    CHECK(findFloating({{"a", 0.0f, 0.2f}}, 0.1f).size() == 1);
    CHECK(floatingTolerance == 0.05f);
}
