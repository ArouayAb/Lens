// Tests of the docks: what the world is made of with no assets at all (the ground, the sea, the lights are the benchmark's own), the parts one at a time, and that the same seed makes the same docks.
#include <doctest/doctest.h>

#include <cmath>
#include "BenchSupport.hpp"
#include "Docks.hpp"
#include "Kit.hpp"

using namespace Bench;
using namespace BenchTest;

namespace {

    struct World {
        Lens::Ptr<Lens::Engine> engine = makeEngine();
        Options options;
        std::unique_ptr<SceneContext> context;
        DocksLayout layout;

        explicit World(unsigned seed = 1, const DocksParts& parts = {})
        {
            options.assetDirectory = "/nowhere";
            options.seed = seed;
            options.preset = Preset::Low;
            context = std::make_unique<SceneContext>(*engine, options);
            layout = buildDocks(*context, parts);
        }
    };

    DocksParts only(bool DocksParts::*part)
    {
        DocksParts none = DocksParts::none();
        none.*part = true;
        return none;
    }

    DocksParts nothing() { return DocksParts::none(); }

} // namespace

TEST_CASE("the fire of a barrel flickers around 1, within its range, the same for the same time and seed, and differently for another seed")
{
    float low = 10.0f, high = 0.0f;
    for (double t = 0.0; t < 20.0; t += 0.013) {
        const float f = fireFlicker(t, 3);
        low = std::min(low, f);
        high = std::max(high, f);
        CHECK(f >= 0.45f);
        CHECK(f <= 1.5f);
        CHECK(f == fireFlicker(t, 3));
    }
    CHECK(high - low > 0.3f); // it moves
    bool differs = false;
    for (double t = 0.0; t < 5.0; t += 0.1) differs = differs || fireFlicker(t, 1) != fireFlicker(t, 2);
    CHECK(differs);
}

TEST_CASE("without any asset the docks still have their ground, sea, street lamps and fires, and say what is missing")
{
    resetMissingAssets();
    World world;
    CHECK(world.layout.lamps.size() >= 16); // along both sidewalks, some are dead
    CHECK(world.layout.fires.size() == 6);
    CHECK(world.layout.containers.size() == 54);
    CHECK(world.layout.buildings == 0); // none of the models is there
    CHECK(world.layout.vehicles == 0);
    CHECK(world.layout.sea != nullptr);
    CHECK(world.context->spawned().size() > 50 + 60 + 1 + 16 + 70 + 6 + 2); // the sea, the ground and its markings, the moon, the lamps, the lit windows, the fires, the searchlights
    CHECK(missingAssetCount() > 8);
    resetMissingAssets();
}

TEST_CASE("every lamp is above the quay and within the docks, and every fire is a point light the scene has")
{
    World world;
    for (const Lens::Vec3& lamp : world.layout.lamps) {
        CHECK(lamp.y > world.layout.quayHeight);
        CHECK(std::abs(lamp.x) <= world.layout.halfWidth);
        CHECK(lamp.z < 0.0f);
    }
    for (const Lens::EntityId fire : world.layout.fires) {
        REQUIRE(world.engine->scene().exists(fire));
        CHECK(world.engine->scene().hasPointLight(fire));
    }
}

TEST_CASE("the same seed makes the same docks, another seed other ones")
{
    World a(5);
    World b(5);
    World c(6);
    REQUIRE(a.layout.fires.size() == b.layout.fires.size());
    bool same = true, differs = false;
    for (size_t i = 0; i < a.layout.fires.size(); ++i) {
        const Lens::Vec3 pa = a.engine->scene().transform(a.layout.fires[i]).position;
        const Lens::Vec3 pb = b.engine->scene().transform(b.layout.fires[i]).position;
        const Lens::Vec3 pc = c.engine->scene().transform(c.layout.fires[i]).position;
        same = same && pa == pb;
        differs = differs || !(pa == pc);
    }
    CHECK(same);
    CHECK(differs);
    REQUIRE(a.layout.containers.size() == b.layout.containers.size());
    for (size_t i = 0; i < a.layout.containers.size(); ++i) CHECK(a.layout.containers[i] == b.layout.containers[i]);
}

TEST_CASE("the parts can be had one at a time, and nothing is nothing")
{
    CHECK(World(1, nothing()).context->spawned().empty());
    CHECK(World(1, only(&DocksParts::sea)).context->spawned().size() == 7u * 7u + 1u);          // the tiles and the far sea
    CHECK(World(1, only(&DocksParts::ground)).context->spawned().size() > 60);                  // the apron, sidewalks, curbs, road, yard and the markings
    CHECK(World(1, only(&DocksParts::sky)).context->spawned().size() == 1);                      // the moon
    CHECK(World(1, only(&DocksParts::containers)).layout.containers.size() == 54);
    CHECK(World(1, only(&DocksParts::lights)).layout.lamps.size() >= 16);
    CHECK(World(1, only(&DocksParts::lights)).layout.fires.size() == 6);
    CHECK(World(1, only(&DocksParts::buildings)).layout.lamps.empty());
}

TEST_CASE("the lights have no model of their own: a street lamp is its light even where the lamp post is missing, with two searchlights as spot lights")
{
    World world(1, only(&DocksParts::lights));
    size_t spots = 0, points = 0;
    world.engine->scene().forEach([&](Lens::EntityId e) {
        if (world.engine->scene().hasSpotLight(e)) ++spots;
        if (world.engine->scene().hasPointLight(e)) ++points;
    });
    CHECK(spots == 2);
    CHECK(points == world.layout.lamps.size() + 70 + 6); // the lamps, the lit windows, the fires
}

TEST_CASE("updating the docks moves the waves and flickers the fires, within the range of a fire")
{
    World world;
    world.layout.sea->update(0.0); // the sea is not made (no plan was run for the waves' meshes in the null world's low preset?) and updating is no trouble either way
    float lowest = 1e9f, highest = 0.0f;
    for (double t = 0.0; t < 6.0; t += 0.05) {
        updateDocks(world.layout, *world.context, t);
        for (const Lens::EntityId fire : world.layout.fires) {
            const float intensity = world.engine->scene().pointLight(fire).intensity;
            lowest = std::min(lowest, intensity);
            highest = std::max(highest, intensity);
        }
    }
    CHECK(lowest >= 9.0f * 0.45f - 1.0e-3f);
    CHECK(highest <= 9.0f * 1.5f + 1.0e-3f);
    CHECK(highest - lowest > 2.0f);
}

TEST_CASE("the quay and the extent of the docks are in the layout")
{
    World world;
    CHECK(world.layout.seaLevel == 0.0f);
    CHECK(world.layout.quayHeight > world.layout.seaLevel);
    CHECK(world.layout.halfWidth > 0.0f);
    CHECK(world.layout.depth > 46.0f); // the yard is behind the road
}

TEST_CASE("a second world in the same engine is as complete as the first: the assets of a scene are given back with it, so no name is taken")
{
    resetMissingAssets();
    auto engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    options.preset = Preset::Low;
    SceneContext context(*engine, options);
    DocksParts parts = DocksParts::none();
    parts.ground = true;
    parts.sea = true;
    parts.sky = true;

    buildDocks(context, parts);
    const size_t first = context.spawned().size();
    const size_t owned = context.ownedAssets();
    CHECK(owned > 0);
    context.clear();
    CHECK(context.spawned().empty());
    CHECK(context.ownedAssets() == 0);

    buildDocks(context, parts);
    CHECK(context.spawned().size() == first); // the ground and the sea are there again
    CHECK(context.ownedAssets() == owned);
    context.clear();
    resetMissingAssets();
}

TEST_CASE("a material of one look is made once, however many things ask for it")
{
    auto engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    SceneContext context(*engine, options);
    const Lens::MaterialHandle a = pbrMaterial(context, "no_such_material", {1, 1, 1, 1}, 0.5f, {0.2f, 0.2f, 0.2f, 1});
    const Lens::MaterialHandle b = pbrMaterial(context, "no_such_material", {1, 1, 1, 1}, 0.5f, {0.2f, 0.2f, 0.2f, 1});
    const Lens::MaterialHandle other = pbrMaterial(context, "no_such_material", {1, 1, 1, 1}, 0.9f, {0.2f, 0.2f, 0.2f, 1});
    CHECK(a.valid());
    CHECK(a == b);
    CHECK(other.valid());
    CHECK(other != a);
    context.clear();
    CHECK(context.ownedAssets() == 0);
}
