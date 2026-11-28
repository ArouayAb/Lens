// Tests of the patrol: the walkers it makes for a preset, that they move along their routes, and that it is scored by the frame.
#include <doctest/doctest.h>

#include "BenchSupport.hpp"
#include "Patrol.hpp"
#include "Routes.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("the patrol is scored by the frame, on the frame clock")
{
    const auto scene = makePatrolScene();
    CHECK(std::string(scene->name()) == "patrol");
    CHECK(scene->timeBase() == TimeBase::Frames);
    CHECK(scene->measure(7.0, 99.0) == 7.0);
}

TEST_CASE("the guards and drones of a preset are made, and they move as time goes")
{
    Lens::Ptr<Lens::Engine> engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    options.preset = Preset::Low;
    SceneContext context(*engine, options);
    BuildPlan plan;
    const auto scene = makePatrolScene();
    scene->build(context, plan);
    plan.runAll();

    std::vector<Lens::EntityId> walkers;
    engine->scene().forEach([&](Lens::EntityId e) {
        const std::string name = engine->scene().name(e);
        if (name == "Guard" || name == "Drone") walkers.push_back(e);
    });
    CHECK(walkers.size() == guardCount(Preset::Low) + droneCount(Preset::Low));

    std::vector<Lens::Vec3> before;
    for (const Lens::EntityId e : walkers) before.push_back(engine->scene().transform(e).position);
    scene->update(context, 0.0);
    scene->update(context, 1.0);
    size_t moved = 0;
    for (size_t i = 0; i < walkers.size(); ++i) moved += (engine->scene().transform(walkers[i]).position == before[i] ? 0 : 1);
    CHECK(moved > walkers.size() / 2);
}
