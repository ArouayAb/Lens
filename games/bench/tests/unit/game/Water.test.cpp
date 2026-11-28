// Tests of the water: the loop of meshes, the tiles, and what floats, on the null backend with the meshes made for real.
#include <doctest/doctest.h>

#include <cmath>
#include "BenchSupport.hpp"
#include "Water.hpp"

using namespace Bench;
using namespace BenchTest;

namespace {

    struct World {
        Lens::Ptr<Lens::Engine> engine = makeEngine();
        Options options;
        std::unique_ptr<SceneContext> context;
        BuildPlan plan;
        std::shared_ptr<Water> water;

        explicit World(Preset preset = Preset::Low, int tiles = 2)
        {
            options.preset = preset;
            context = std::make_unique<SceneContext>(*engine, options);
            water = Water::plan(*context, plan, 0.0f, tiles, tiles);
        }
    };

} // namespace

TEST_CASE("the better the preset the more moments of the loop and the finer the patch")
{
    const Water::Detail low = Water::detailFor(Preset::Low);
    const Water::Detail medium = Water::detailFor(Preset::Medium);
    const Water::Detail high = Water::detailFor(Preset::High);
    const Water::Detail ultra = Water::detailFor(Preset::Ultra);
    CHECK(low.keyframes < medium.keyframes);
    CHECK(medium.keyframes < high.keyframes);
    CHECK(high.keyframes < ultra.keyframes);
    CHECK(low.cells < medium.cells);
    CHECK(medium.cells < high.cells);
    CHECK(high.cells < ultra.cells);
    CHECK(ultra.keyframes >= 60); // a moment in a frame at 60 frames a second, or in two
}

TEST_CASE("making the sea is steps with labels, and makes the meshes and the tiles")
{
    World world;
    CHECK(world.plan.count() > 1);
    CHECK(world.plan.nextLabel().find("Waves") == 0);
    world.plan.runAll();
    CHECK(world.water->keyframeCount() == static_cast<size_t>(Water::detailFor(Preset::Low).keyframes));
    CHECK(world.water->tileCount() == 4);
    CHECK(world.context->spawned().size() == 5); // the tiles and the far sea
}

TEST_CASE("a time is a moment of the loop, which comes round every period and never goes beyond the last")
{
    World world;
    world.plan.runAll();
    const double period = static_cast<double>(world.water->field().period);
    const size_t count = world.water->keyframeCount();
    CHECK(world.water->keyframeAt(0.0) == 0);
    CHECK(world.water->keyframeAt(period) == 0);
    CHECK(world.water->keyframeAt(period * 0.5) == count / 2);
    CHECK(world.water->keyframeAt(period * 7.25) == world.water->keyframeAt(period * 0.25));
    CHECK(world.water->keyframeAt(period - 1.0e-9) == count - 1);
    CHECK(world.water->keyframeAt(-3.0) == 0);
}

TEST_CASE("updating shows the moment's mesh on every tile, and does not make anything new")
{
    World world;
    world.plan.runAll();
    const size_t meshes = world.engine->stats().meshes;
    for (double time = 0.0; time < 9.0; time += 0.07) world.water->update(time);
    CHECK(world.engine->stats().meshes == meshes);
    // After an update the first tile has the mesh of that moment.
    Lens::Scene& scene = world.engine->scene();
    world.water->update(1.0);
    const Lens::MeshHandle at1 = scene.meshRenderer(world.context->spawned().front()).mesh;
    world.water->update(2.0);
    const Lens::MeshHandle at2 = scene.meshRenderer(world.context->spawned().front()).mesh;
    CHECK(at1.valid());
    CHECK_FALSE(at1 == at2);
    world.water->update(1.0 + world.water->field().period);
    CHECK(scene.meshRenderer(world.context->spawned().front()).mesh == at1); // the loop comes round
}

TEST_CASE("a floater rises and falls with the water at its place, keeps its place sideways and its yaw, and a missing model is not a floater")
{
    World world;
    world.plan.runAll();
    Lens::Scene& scene = world.engine->scene();
    const Lens::EntityId ship = scene.create("Ship");
    world.water->addFloater(ship, {10.0f, 2.0f, 30.0f}, 90.0f);
    world.water->addFloater({}, {0.0f, 0.0f, 0.0f}, 0.0f); // the model did not load
    CHECK(world.water->floaterCount() == 1);
    float highest = -1e9f, lowest = 1e9f;
    for (double time = 0.0; time < 4.0; time += 0.1) {
        world.water->update(time);
        const Lens::Vec3 position = scene.transform(ship).position;
        CHECK(position.x == doctest::Approx(10.0f));
        CHECK(position.z == doctest::Approx(30.0f));
        highest = std::max(highest, position.y);
        lowest = std::min(lowest, position.y);
    }
    CHECK(highest - lowest > 0.3f); // it goes up and down
    CHECK(lowest > 2.0f - 1.6f); // by what the waves give, not by much more
    CHECK(highest < 2.0f + 1.6f);
}

TEST_CASE("a floater with no lean stays level, and one that leans tilts with the surface")
{
    World world;
    world.plan.runAll();
    Lens::Scene& scene = world.engine->scene();
    const Lens::EntityId level = scene.create("Level");
    const Lens::EntityId leaning = scene.create("Leaning");
    world.water->addFloater(level, {5.0f, 0.0f, 20.0f}, 0.0f, 0.0f);
    world.water->addFloater(leaning, {5.0f, 0.0f, 20.0f}, 0.0f, 1.0f);
    world.water->update(1.1);
    const Lens::Vec3 up{0.0f, 1.0f, 0.0f};
    CHECK(dot(scene.transform(level).rotation * up, up) == doctest::Approx(1.0f).epsilon(1.0e-4));
    CHECK(dot(scene.transform(leaning).rotation * up, up) < 0.9999f); // leans
}
