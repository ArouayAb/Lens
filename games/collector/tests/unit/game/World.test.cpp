// Tests of Collector's World.
#include <doctest/doctest.h>

#include "game/Layers.hpp"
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
    // 8 coins and 4 hazards: all of them fit in the 128 lights the renderer uses at a time.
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
    CHECK(scene.entityCount() == 1 + 4 + orb + 8 * coinSize + 4 * hazard + 4 + 1 + 1); // the floor, the walls, the player, coins, hazards, the four crates, the sun and the camera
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

TEST_CASE("everything the player can touch has a collider in the right group: walls block, coins and hazards are zones")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();

    const Lens::Collider player = scene.collider(game.world().player());
    CHECK(player.shape == Lens::ColliderShape::Sphere);
    CHECK_FALSE(player.trigger);
    CHECK(player.layer == Layer::player);
    CHECK(player.mask == (Layer::wall | Layer::crate)); // it is stopped by walls, and its body shoves the crates

    for (const char* wall : {"Wall North", "Wall South", "Wall West", "Wall East"}) {
        const Lens::Collider collider = scene.collider(scene.find(wall));
        CHECK(collider.shape == Lens::ColliderShape::Box);
        CHECK_FALSE(collider.trigger);
        CHECK(collider.layer == Layer::wall);
    }
    for (const Lens::EntityId coin : game.world().coins()) {
        CHECK(scene.collider(coin).trigger);
        CHECK(scene.collider(coin).layer == Layer::coin);
    }
    for (const Lens::EntityId hazard : game.world().hazards()) {
        CHECK(scene.collider(hazard).trigger);
        CHECK(scene.collider(hazard).layer == Layer::hazard);
    }

    // The collider is the size the game says, whatever the scale of the entity: the player's sphere is as big as its radius.
    Lens::EntityId found[4];
    const Lens::Vec3 at = engine->scene().worldMatrix(game.world().player())[3].xyz();
    CHECK(engine->physics().overlapSphere(at, 0.01f, Layer::player, found, 4) == 1);
    CHECK(engine->physics().overlapSphere(at + Lens::Vec3{World::playerRadius + 0.05f, 0, 0}, 0.01f, Layer::player, found, 4) == 0);
    CHECK(engine->physics().overlapSphere(at + Lens::Vec3{World::playerRadius - 0.05f, 0, 0}, 0.01f, Layer::player, found, 4) == 1);
}

TEST_CASE("the floor and the walls are static bodies, the player is a kinematic one, and the crates are dynamic and fall to the floor and rest on it")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();

    CHECK(scene.rigidBody(scene.find("Floor")).type == Lens::BodyType::Static);
    CHECK(scene.rigidBody(scene.find("Wall North")).type == Lens::BodyType::Static);
    CHECK(scene.rigidBody(game.world().player()).type == Lens::BodyType::Kinematic);

    Lens::EntityId crate = scene.find("Crate");
    REQUIRE(crate != Lens::NullEntityId);
    CHECK(scene.rigidBody(crate).type == Lens::BodyType::Dynamic);
    CHECK(scene.collider(crate).layer == Layer::crate);
    const float start = scene.transform(crate).position.y;

    runFrames(*engine, 120); // a second and a bit: the crates fall, and the simulation puts them on the floor
    const float resting = scene.transform(crate).position.y;
    CHECK(resting < start);
    CHECK(resting > 0.35f);     // not through the floor...
    CHECK(resting < 0.6f);      // ...and on it: a crate 0.9 high rests with its middle 0.45 above the floor
}

TEST_CASE("the player pushes a crate by walking into it")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();
    runFrames(*engine, 120); // the crates come to rest

    const Lens::EntityId crate = scene.find("Crate");
    const Lens::Vec3 at = scene.transform(crate).position;
    scene.transform(game.world().player()).position = {at.x - 2.0f, 0.45f, at.z}; // two to the left of it, on the same line
    runFrames(*engine, 2);
    engine->inputSink().keyEvent(Lens::Key::D, true); // walk right, at the crate
    runFrames(*engine, 90);
    CHECK(scene.transform(crate).position.x > at.x + 0.3f); // it was shoved along
}

TEST_CASE("the arena has fog from the first round, and a new round leaves the fog as the player has it")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    Lens::Scene& scene = engine->scene();
    CHECK(scene.fog() == World::arenaFog());
    CHECK(World::arenaFog().density > 0.0f);

    Lens::Fog off = scene.fog();
    off.density = 0.0f;
    scene.setFog(off); // the player turned it off
    game.restart();
    CHECK(scene.fog().density == 0.0f); // a new round builds the world again, not the fog
}

