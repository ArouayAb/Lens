// Tests of the avalanche: the cargo it makes for a preset, that the collapse happens once and takes crates away, and that it scores the physics step.
#include <doctest/doctest.h>

#include "Avalanche.hpp"
#include "BenchSupport.hpp"
#include "StackPlan.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("the avalanche is scored by the time of the physics step, on the real-time clock")
{
    const auto scene = makeAvalancheScene();
    CHECK(std::string(scene->name()) == "avalanche");
    CHECK(scene->timeBase() == TimeBase::RealTime);
    CHECK(scene->measure(99.0, 4.5) == 4.5);
    CHECK(std::string(scene->metric()) == "physics ms");
}

TEST_CASE("the low preset makes about its budget of crates, and the collapse takes some away, once")
{
    Lens::Ptr<Lens::Engine> engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    options.preset = Preset::Low;
    SceneContext context(*engine, options);
    BuildPlan plan;
    const auto scene = makeAvalancheScene();
    scene->build(context, plan);
    plan.runAll();

    size_t crates = 0;
    engine->scene().forEach([&](Lens::EntityId e) {
        if (std::string(engine->scene().name(e)) == "Crate") ++crates;
    });
    CHECK(crates > 0);
    CHECK(crates <= cargoBudget(Preset::Low) + 960);

    scene->update(context, 0.5);
    size_t before = 0;
    engine->scene().forEach([&](Lens::EntityId e) { before += std::string(engine->scene().name(e)) == "Crate" ? 1 : 0; });
    CHECK(before == crates); // not yet
    scene->update(context, 2.0);
    size_t after = 0, blocks = 0;
    engine->scene().forEach([&](Lens::EntityId e) {
        after += std::string(engine->scene().name(e)) == "Crate" ? 1 : 0;
        blocks += std::string(engine->scene().name(e)) == "Wrecking block" ? 1 : 0;
    });
    CHECK(after < crates);
    CHECK(blocks == 16);
    scene->update(context, 3.0);
    size_t again = 0;
    engine->scene().forEach([&](Lens::EntityId e) { again += std::string(engine->scene().name(e)) == "Crate" ? 1 : 0; });
    CHECK(again == after); // the collapse is made once
}
