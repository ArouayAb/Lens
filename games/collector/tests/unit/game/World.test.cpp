// Tests of Collector's World.
#include <doctest/doctest.h>

#include "game/World.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("coins glow gold and hazards red, and a coin takes its glow with it when it is picked up")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();

    for (const Lens::EntityId coin : game.world().coins()) {
        REQUIRE(scene.hasPointLight(coin));
        const Lens::PointLight glow = scene.pointLight(coin);
        CHECK(glow.color.r > glow.color.b); // gold
        CHECK(glow.color.g > glow.color.b);
    }
    for (const Lens::EntityId hazard : game.world().hazards()) {
        REQUIRE(scene.hasPointLight(hazard));
        const Lens::PointLight glow = scene.pointLight(hazard);
        CHECK(glow.color.r > 0.9f);         // red
        CHECK(glow.color.g < 0.3f);
        CHECK(glow.intensity > scene.pointLight(game.world().coins()[0]).intensity); // hazards glow stronger than coins
    }
    // 8 coins and 4 hazards: all of them fit in the 16 lights the renderer uses at a time.
    CHECK(game.world().coins().size() + game.world().hazards().size() <= 16);

    const Lens::EntityId coin = game.world().coins()[0];
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);
    CHECK_FALSE(scene.hasPointLight(coin)); // the entity is gone, and so is its light
}

TEST_CASE("the arena has a warm sun and a cool ambient light")
{
    auto engine = makeEngine();
    RoundConfig config;
    const Round game(*engine, config);
    const Lens::Color ambient = engine->scene().ambient();
    CHECK(ambient.b > ambient.r);                                   // a little blue
    const Lens::DirectionalLight sun = engine->scene().light(engine->scene().find("Sun"));
    CHECK(sun.color.r >= sun.color.b);                              // warm
}

TEST_CASE("with the asset folder the objects are models, and their parts follow them")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();

    // A root entity per object, and below it what the model has: a node for every node of its file, and one for each mesh of a node that has several.
    // (Loading a file again gives the same model: the assets share what was loaded from one path.)
    const auto entitiesOf = [&](const char* file) {
        const Lens::ModelHandle model = engine->assets().loadModel((std::string(COLLECTOR_ASSET_DIR) + "/models/" + file).c_str());
        REQUIRE(model.valid());
        return engine->assets().modelEntityCount(model);
    };
    const size_t orb = entitiesOf("player.glb");
    const size_t hazard = entitiesOf("hazard.glb");
    const size_t coinSize = entitiesOf("coin.glb");
    CHECK(scene.entityCount() == 1 + 4 + orb + 8 * coinSize + 4 * hazard + 1 + 1);
    CHECK_FALSE(scene.hasMesh(game.world().player())); // the root only moves things; its parts are what is drawn
    CHECK(scene.hasPointLight(game.world().player()));  // the orb lights what is around it

    // Picking a coin up removes its parts too.
    const Lens::EntityId coin = game.world().coins().front();
    const size_t before = scene.entityCount();
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);
    CHECK(scene.entityCount() == before - coinSize); // the coin goes with every entity below it
}

TEST_CASE("the walls repeat their picture with the length of the wall")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    const Round game(*engine, config);
    const Lens::EntityId north = engine->scene().find("Wall North");
    const Lens::EntityId west = engine->scene().find("Wall West");
    REQUIRE(north != Lens::NullEntityId);
    REQUIRE(west != Lens::NullEntityId);
    CHECK(engine->scene().meshRenderer(north).material == engine->assets().findMaterial("collector.wall"));
    CHECK(engine->scene().meshRenderer(north).mesh != engine->scene().meshRenderer(west).mesh); // different sizes, different uvs
}

TEST_CASE("the floor is reused when a new round starts")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    const Lens::EntityId first = engine->scene().find("Floor");
    const Lens::MeshHandle mesh = engine->scene().meshRenderer(first).mesh;

    game.restart();
    const Lens::EntityId second = engine->scene().find("Floor");
    REQUIRE(second != Lens::NullEntityId);
    CHECK(engine->scene().meshRenderer(second).mesh == mesh); // not a new mesh for every round
}
