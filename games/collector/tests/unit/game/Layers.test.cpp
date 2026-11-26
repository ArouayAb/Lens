// Tests of Layers: the groups of colliders in Collector.
#include <doctest/doctest.h>

#include "game/Layers.hpp"

using namespace Collector;

TEST_CASE("every group is a bit of its own, so a mask can say any of them")
{
    const uint32_t all[] = {Layer::player, Layer::wall, Layer::coin, Layer::hazard, Layer::crate};
    uint32_t seen = 0;
    for (const uint32_t layer : all) {
        CHECK(layer != 0);
        CHECK((layer & (layer - 1)) == 0); // one bit
        CHECK((seen & layer) == 0);        // not one that another group has
        seen |= layer;
    }
}
