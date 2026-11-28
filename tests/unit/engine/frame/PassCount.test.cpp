// Tests of PassCount: what a pass of the frame reports starts at nothing.
#include <doctest/doctest.h>

#include "engine/frame/PassCount.hpp"

using namespace Lens::Internal;

TEST_CASE("a pass that drew nothing reports nothing")
{
    const PassCount count;
    CHECK(count.drawCalls == 0);
    CHECK(count.triangles == 0);
    CHECK(count.entitiesSeen == 0);
    CHECK(count.entitiesDrawn == 0);
}
