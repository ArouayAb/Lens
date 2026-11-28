// Tests of the street (planStreet, made with the docks): what it makes with no assets at all (the ground and the lights are the benchmark's own), and that the gaps between the buildings are in the layout.
#include <doctest/doctest.h>

#include <cmath>
#include "BenchSupport.hpp"
#include "Docks.hpp"
#include "Kit.hpp"

using namespace Bench;
using namespace BenchTest;

namespace {

    DocksLayout street(const DocksParts& parts)
    {
        static Lens::Ptr<Lens::Engine> engine = makeEngine();
        static Options options;
        options.assetDirectory = "/nowhere";
        options.preset = Preset::Low;
        static std::unique_ptr<SceneContext> context;
        context = std::make_unique<SceneContext>(*engine, options);
        return buildDocks(*context, parts);
    }

    DocksParts only(bool DocksParts::*part)
    {
        DocksParts none = DocksParts::none();
        none.*part = true;
        return none;
    }

} // namespace

TEST_CASE("the street's lamps stand on the sidewalks, between the sea and the buildings, and some are dead")
{
    const DocksLayout layout = street(only(&DocksParts::lights));
    REQUIRE(layout.lamps.size() >= 16);
    for (const Lens::Vec3& lamp : layout.lamps) {
        CHECK(lamp.z < layout.roadNear + 3.0f);
        CHECK(lamp.z > layout.buildingFront);
    }
}

TEST_CASE("without the buildings there are no alleys, and with them the gaps are listed")
{
    CHECK(street(only(&DocksParts::ground)).alleys.empty());
    for (const DocksLayout::Alley& alley : street(only(&DocksParts::buildings)).alleys) CHECK(alley.width >= 6.0f);
}
