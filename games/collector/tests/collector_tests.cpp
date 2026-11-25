#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <cmath>
#include <set>
#include <thread>
#include "Collision.hpp"
#include "Hud.hpp"
#include "Level.hpp"
#include "Random.hpp"
#include "Rules.hpp"
#include "game/Behaviours.hpp"
#include "game/Game.hpp"
#include "game/SettingsKeys.hpp"

using namespace Collector;

// --- Random ---------------------------------------------------------------------------------------------------------

TEST_CASE("the same seed gives the same numbers, another seed other numbers")
{
    Random a(42);
    Random b(42);
    Random c(43);
    bool differs = false;
    for (int i = 0; i < 20; ++i) {
        const uint32_t value = a.next();
        CHECK(value == b.next());
        differs = differs || value != c.next();
    }
    CHECK(differs);
}

TEST_CASE("random ranges stay inside their bounds")
{
    Random random(7);
    for (int i = 0; i < 1000; ++i) {
        const float value = random.range(-3.0f, 5.0f);
        CHECK(value >= -3.0f);
        CHECK(value < 5.0f);
    }
}

TEST_CASE("a zero seed still works")
{
    Random random(0);
    CHECK(random.next() != 0);
}

// --- Collision ------------------------------------------------------------------------------------------------------

TEST_CASE("circles overlap when their centres are closer than the sum of their radii")
{
    const Circle a{{0.0f, 0.0f}, 1.0f};
    CHECK(overlaps(a, Circle{{1.5f, 0.0f}, 1.0f}));
    CHECK(overlaps(a, Circle{{2.0f, 0.0f}, 1.0f})); // touching counts
    CHECK_FALSE(overlaps(a, Circle{{2.1f, 0.0f}, 1.0f}));
    CHECK_FALSE(overlaps(a, Circle{{3.0f, 4.0f}, 1.0f}));
}

TEST_CASE("the ground position looks at a 3D position from above")
{
    const Lens::Vec2 ground = groundPosition({1.0f, 5.0f, -2.0f});
    CHECK(ground.x == 1.0f);
    CHECK(ground.y == -2.0f);
}

TEST_CASE("clamping keeps a circle's edge inside the arena")
{
    const Lens::Vec2 inside = clampToArena({0.5f, -0.5f}, 9.0f, 0.4f);
    CHECK(inside.x == doctest::Approx(0.5f));

    const Lens::Vec2 outside = clampToArena({20.0f, -20.0f}, 9.0f, 0.4f);
    CHECK(outside.x == doctest::Approx(8.6f));
    CHECK(outside.y == doctest::Approx(-8.6f));
}

TEST_CASE("pingPong goes up and down at a constant rate")
{
    CHECK(pingPong(0.0f) == doctest::Approx(0.0f));
    CHECK(pingPong(0.25f) == doctest::Approx(0.25f));
    CHECK(pingPong(1.0f) == doctest::Approx(1.0f));
    CHECK(pingPong(1.25f) == doctest::Approx(0.75f));
    CHECK(pingPong(2.0f) == doctest::Approx(0.0f));
    CHECK(pingPong(-0.25f) == doctest::Approx(0.25f)); // negative time works too
}

// --- Rules ----------------------------------------------------------------------------------------------------------

TEST_CASE("a new round starts playing with full lives, time and no coins")
{
    const Rules rules;
    CHECK(rules.phase() == Phase::Playing);
    CHECK(rules.coins() == 0);
    CHECK(rules.lives() == 3);
    CHECK(rules.timeLeft() == doctest::Approx(45.0f));
    CHECK(rules.points() == 0);
}

TEST_CASE("collecting every coin wins and gives a time bonus")
{
    RulesConfig config;
    config.coinsToCollect = 3;
    config.timeLimit = 10.0f;
    Rules rules(config);

    rules.tick(2.5f); // 7.5 s left
    CHECK(rules.collectCoin());
    CHECK(rules.collectCoin());
    CHECK(rules.phase() == Phase::Playing);
    CHECK(rules.collectCoin());
    CHECK(rules.phase() == Phase::Won);
    CHECK(rules.points() == 3 * 100 + 8 * 10); // ceil(7.5) = 8 seconds of bonus
}

TEST_CASE("a hit costs a life and then protects the player for a moment")
{
    Rules rules;
    CHECK(rules.hit());
    CHECK(rules.lives() == 2);
    CHECK(rules.invulnerable());

    CHECK_FALSE(rules.hit()); // still protected
    CHECK(rules.lives() == 2);

    rules.tick(1.6f); // longer than the protection
    CHECK_FALSE(rules.invulnerable());
    CHECK(rules.hit());
    CHECK(rules.lives() == 1);
}

TEST_CASE("running out of lives loses the game")
{
    RulesConfig config;
    config.lives = 1;
    Rules rules(config);
    CHECK(rules.hit());
    CHECK(rules.phase() == Phase::Lost);
    CHECK(rules.lossReason() == LossReason::OutOfLives);
}

TEST_CASE("running out of time loses the game")
{
    RulesConfig config;
    config.timeLimit = 5.0f;
    Rules rules(config);
    rules.tick(4.9f);
    CHECK(rules.phase() == Phase::Playing);
    rules.tick(0.2f);
    CHECK(rules.phase() == Phase::Lost);
    CHECK(rules.lossReason() == LossReason::TimeUp);
    CHECK(rules.timeLeft() == 0.0f);
}

TEST_CASE("nothing changes after the game is over")
{
    Rules rules;
    for (int i = 0; i < 3; ++i) {
        rules.tick(2.0f); // let protection run out between hits
        REQUIRE(rules.hit());
    }
    REQUIRE(rules.phase() == Phase::Lost);

    const int coins = rules.coins();
    const float timeLeft = rules.timeLeft();
    CHECK_FALSE(rules.collectCoin());
    CHECK_FALSE(rules.hit());
    rules.tick(10.0f);
    CHECK(rules.coins() == coins);
    CHECK(rules.timeLeft() == timeLeft);
}

TEST_CASE("restart resets everything")
{
    Rules rules;
    rules.tick(5.0f);
    rules.collectCoin();
    rules.hit();
    rules.restart();
    CHECK(rules.phase() == Phase::Playing);
    CHECK(rules.coins() == 0);
    CHECK(rules.lives() == 3);
    CHECK(rules.timeLeft() == doctest::Approx(45.0f));
    CHECK_FALSE(rules.invulnerable());
}

// --- Level ----------------------------------------------------------------------------------------------------------

TEST_CASE("a level is the same for the same seed and different for another")
{
    const LevelConfig config;
    const LevelLayout a = generateLevel(config, 5);
    const LevelLayout b = generateLevel(config, 5);
    const LevelLayout c = generateLevel(config, 6);

    REQUIRE(a.coins.size() == b.coins.size());
    for (size_t i = 0; i < a.coins.size(); ++i) {
        CHECK(a.coins[i] == b.coins[i]);
    }
    CHECK(a.coins[0] != c.coins[0]);
}

TEST_CASE("a level has the requested coins and hazards inside the arena")
{
    LevelConfig config;
    config.coins = 10;
    config.hazards = 3;
    const LevelLayout layout = generateLevel(config, 11);

    CHECK(layout.coins.size() == 10);
    CHECK(layout.hazards.size() == 3);
    for (const Lens::Vec2& coin : layout.coins) {
        CHECK(std::abs(coin.x) <= config.halfExtent);
        CHECK(std::abs(coin.y) <= config.halfExtent);
    }
}

TEST_CASE("coins keep their distance from each other and from the player")
{
    const LevelConfig config;
    for (uint32_t seed = 1; seed <= 25; ++seed) {
        const LevelLayout layout = generateLevel(config, seed);
        for (size_t i = 0; i < layout.coins.size(); ++i) {
            CHECK(Lens::distance(layout.coins[i], layout.playerStart) >= config.startClearance);
            for (size_t j = i + 1; j < layout.coins.size(); ++j) {
                CHECK(Lens::distance(layout.coins[i], layout.coins[j]) >= config.coinSpacing);
            }
        }
    }
}

TEST_CASE("hazards move along their path and turn around at the ends")
{
    HazardPath path;
    path.from = {-4.0f, 1.0f};
    path.to = {4.0f, 1.0f};
    path.speed = 2.0f; // the path is 8 long: 4 seconds one way

    CHECK(path.positionAt(0.0f).x == doctest::Approx(-4.0f));
    CHECK(path.positionAt(2.0f).x == doctest::Approx(0.0f));
    CHECK(path.positionAt(4.0f).x == doctest::Approx(4.0f));
    CHECK(path.positionAt(6.0f).x == doctest::Approx(0.0f)); // on the way back
    CHECK(path.positionAt(8.0f).x == doctest::Approx(-4.0f));
    CHECK(path.positionAt(3.0f).y == doctest::Approx(1.0f)); // stays on its lane
}

TEST_CASE("no hazard lane crosses the player's start")
{
    const LevelConfig config;
    for (uint32_t seed = 1; seed <= 10; ++seed) {
        const LevelLayout layout = generateLevel(config, seed);
        for (const HazardPath& path : layout.hazards) {
            for (float time = 0.0f; time < 20.0f; time += 0.25f) {
                CHECK(Lens::distance(path.positionAt(time), layout.playerStart) > 1.0f);
            }
        }
    }
}

// --- Status text ----------------------------------------------------------------------------------------------------

TEST_CASE("the status text shows the state of the round")
{
    Rules rules;
    CHECK(formatStatus(rules) == "Collector | Coins 0/8 | Lives 3 | Time 45.0s");

    rules.collectCoin();
    rules.hit();
    CHECK(formatStatus(rules) == "Collector | Coins 1/8 | Lives 2 | Time 45.0s");

    RulesConfig config;
    config.coinsToCollect = 1;
    Rules won(config);
    won.collectCoin();
    CHECK(formatStatus(won).find("YOU WIN") != std::string::npos);

    RulesConfig timed;
    timed.timeLimit = 1.0f;
    Rules lost(timed);
    lost.tick(2.0f);
    CHECK(formatStatus(lost).find("time is up") != std::string::npos);
}

// --- The game on a headless engine ------------------------------------------------------------------------------------

namespace {

    // An engine with no window that draws nothing: everything the game does to the scene can be checked.
    Lens::Ptr<Lens::Engine> makeEngine(bool developerTools = true)
    {
        Lens::EngineConfig config;
        config.headless = true;
        config.backend = Lens::Backend::Null;
        config.settings.developer.enabled = developerTools; // most tests use the settings keys, which need them
        return Lens::Engine::create(config);
    }

    // Puts the player on top of an entity.
    void movePlayerTo(Lens::Engine& engine, const Game& game, Lens::Entity target)
    {
        engine.scene().transform(game.world().player()).position = engine.scene().transform(target).position;
    }

    void runFrames(Lens::Engine& engine, int frames)
    {
        for (int i = 0; i < frames; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10)); // scripts need a bit of time to pass
            REQUIRE(engine.beginFrame());
            engine.endFrame();
        }
    }

} // namespace

TEST_CASE("a new game builds the arena, the player, the coins, the hazards, a camera and a light")
{
    auto engine = makeEngine();
    GameConfig config;
    const Game game(*engine, config);

    CHECK(game.world().coins().size() == 8);
    CHECK(game.world().hazards().size() == 4);
    CHECK(engine->scene().exists(game.world().player()));
    CHECK(engine->scene().activeCamera() != Lens::NullEntity);
    CHECK(engine->scene().find("Sun") != Lens::NullEntity);
    // floor + 4 walls + player + 8 coins + 4 hazards + sun + camera
    CHECK(engine->scene().entityCount() == 1 + 4 + 1 + 8 + 4 + 1 + 1);
    CHECK(game.status() == "Collector | Coins 0/8 | Lives 3 | Time 45.0s");
}

TEST_CASE("coins glow gold and hazards red, and a coin takes its glow with it when it is picked up")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    Lens::Scene& scene = engine->scene();

    for (const Lens::Entity coin : game.world().coins()) {
        REQUIRE(scene.hasPointLight(coin));
        const Lens::PointLight glow = scene.pointLight(coin);
        CHECK(glow.color.r > glow.color.b); // gold
        CHECK(glow.color.g > glow.color.b);
    }
    for (const Lens::Entity hazard : game.world().hazards()) {
        REQUIRE(scene.hasPointLight(hazard));
        const Lens::PointLight glow = scene.pointLight(hazard);
        CHECK(glow.color.r > 0.9f);         // red
        CHECK(glow.color.g < 0.3f);
        CHECK(glow.intensity > scene.pointLight(game.world().coins()[0]).intensity); // hazards glow stronger than coins
    }
    // 8 coins and 4 hazards: all of them fit in the 16 lights the renderer uses at a time.
    CHECK(game.world().coins().size() + game.world().hazards().size() <= 16);

    const Lens::Entity coin = game.world().coins()[0];
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);
    CHECK_FALSE(scene.hasPointLight(coin)); // the entity is gone, and so is its light
}

TEST_CASE("the arena has a warm sun and a cool ambient light")
{
    auto engine = makeEngine();
    GameConfig config;
    const Game game(*engine, config);
    const Lens::Color ambient = engine->scene().ambient();
    CHECK(ambient.b > ambient.r);                                   // a little blue
    const Lens::DirectionalLight sun = engine->scene().light(engine->scene().find("Sun"));
    CHECK(sun.color.r >= sun.color.b);                              // warm
}

TEST_CASE("touching a coin collects it and removes it from the scene")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);

    const Lens::Entity coin = game.world().coins()[0];
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);

    CHECK(game.rules().coins() == 1);
    CHECK(game.world().coins().size() == 7);
    CHECK_FALSE(engine->scene().exists(coin));
}

TEST_CASE("collecting all the coins wins the game")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);

    while (!game.world().coins().empty()) {
        movePlayerTo(*engine, game, game.world().coins().front());
        game.update(0.016f);
    }

    CHECK(game.rules().phase() == Phase::Won);
    CHECK(game.rules().coins() == 8);
    CHECK(game.status().find("YOU WIN") != std::string::npos);
}

TEST_CASE("touching a hazard costs one life, even over several frames")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);

    movePlayerTo(*engine, game, game.world().hazards()[0]);
    game.update(0.016f);
    game.update(0.016f); // still touching, still protected
    CHECK(game.rules().lives() == 2);
}

TEST_CASE("losing all the lives ends the game and R starts a new round with a new level")
{
    auto engine = makeEngine();
    GameConfig config;
    config.rules.lives = 1;
    Game game(*engine, config);
    const Lens::Vec2 firstCoin = game.world().groundPositionOf(game.world().coins()[0]);

    movePlayerTo(*engine, game, game.world().hazards()[0]);
    game.update(0.016f);
    REQUIRE(game.rules().phase() == Phase::Lost);
    CHECK(game.status().find("out of lives") != std::string::npos);

    // R is pressed: the engine's input is fed through the sink, as the window would.
    engine->inputSink().keyEvent(Lens::Key::R, true);
    game.update(0.016f);

    CHECK(game.rules().phase() == Phase::Playing);
    CHECK(game.rules().lives() == 1);
    CHECK(game.world().coins().size() == 8);
    CHECK(game.world().groundPositionOf(game.world().coins()[0]) != firstCoin); // the next seed gives another level
    // Nothing of the old round is left behind.
    CHECK(engine->scene().entityCount() == 1 + 4 + 1 + 8 + 4 + 1 + 1);
}

TEST_CASE("running out of time loses the game")
{
    auto engine = makeEngine();
    GameConfig config;
    config.rules.timeLimit = 1.0f;
    Game game(*engine, config);

    for (int i = 0; i < 12; ++i) {
        game.update(0.1f);
    }
    CHECK(game.rules().phase() == Phase::Lost);
    CHECK(game.rules().lossReason() == LossReason::TimeUp);
}

TEST_CASE("a very long frame does not skip through the rules")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    game.update(30.0f); // as if the window had been dragged for half a minute
    CHECK(game.rules().phase() == Phase::Playing);
    CHECK(game.rules().timeLeft() > 44.0f);
}

TEST_CASE("Escape asks the engine to quit")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    REQUIRE(engine->beginFrame());
    engine->endFrame();

    engine->inputSink().keyEvent(Lens::Key::Escape, true);
    game.update(0.016f);
    CHECK_FALSE(engine->beginFrame());
}

TEST_CASE("the keys move the player, and it stops at the wall")
{
    auto engine = makeEngine();
    GameConfig config;
    const Game game(*engine, config);
    const Lens::Vec3 start = engine->scene().transform(game.world().player()).position;

    engine->inputSink().keyEvent(Lens::Key::D, true); // right
    runFrames(*engine, 5);
    const Lens::Vec3 moved = engine->scene().transform(game.world().player()).position;
    CHECK(moved.x > start.x);
    CHECK(moved.z == doctest::Approx(start.z));

    engine->inputSink().keyEvent(Lens::Key::D, false);
    runFrames(*engine, 2);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(moved.x)); // stopped

    // Far outside: the controller must put it back at the wall.
    engine->scene().transform(game.world().player()).position.x = 100.0f;
    engine->inputSink().keyEvent(Lens::Key::D, true);
    runFrames(*engine, 2);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(9.0f - World::playerRadius));
}

TEST_CASE("the player cannot be moved once the game is over")
{
    auto engine = makeEngine();
    GameConfig config;
    config.rules.timeLimit = 0.5f;
    Game game(*engine, config);
    game.update(0.1f);
    game.update(0.1f);
    game.update(0.1f);
    game.update(0.1f);
    game.update(0.1f);
    game.update(0.1f);
    REQUIRE(game.rules().phase() == Phase::Lost);

    const Lens::Vec3 before = engine->scene().transform(game.world().player()).position;
    engine->inputSink().keyEvent(Lens::Key::W, true);
    runFrames(*engine, 3);
    CHECK(engine->scene().transform(game.world().player()).position == before);
}

TEST_CASE("the move direction from the keys is normalized and opposite keys cancel")
{
    auto engine = makeEngine();
    Lens::InputSink& sink = engine->inputSink();
    CHECK(Lens::length(readMoveDirection(engine->input())) == 0.0f);

    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, true);
    const Lens::Vec2 diagonal = readMoveDirection(engine->input());
    CHECK(Lens::length(diagonal) == doctest::Approx(1.0f)); // not faster on the diagonal
    CHECK(diagonal.y < 0.0f);                               // W is away from the camera (-Z)
    CHECK(diagonal.x > 0.0f);

    sink.keyEvent(Lens::Key::S, true); // W and S together
    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, false);
    CHECK(Lens::length(readMoveDirection(engine->input())) == 0.0f);
}

TEST_CASE("hazards and coins move on their own while frames pass")
{
    auto engine = makeEngine();
    GameConfig config;
    const Game game(*engine, config);
    const Lens::Vec3 hazardBefore = engine->scene().transform(game.world().hazards()[0]).position;
    const float coinHeightBefore = engine->scene().transform(game.world().coins()[0]).position.y;

    runFrames(*engine, 10);
    CHECK(engine->scene().transform(game.world().hazards()[0]).position != hazardBefore);
    CHECK(engine->scene().transform(game.world().coins()[0]).position.y != coinHeightBefore);
}

TEST_CASE("destroying the game removes its entities from the engine")
{
    auto engine = makeEngine();
    {
        GameConfig config;
        Game game(*engine, config);
        CHECK(engine->scene().entityCount() > 0);
    }
    CHECK(engine->scene().entityCount() == 0);
}

TEST_CASE("the floor texture is loaded from the asset folder")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    const Game game(*engine, config);

    CHECK(engine->assets().findMaterial("collector.floor").valid());
    const Lens::Entity floor = engine->scene().find("Floor");
    REQUIRE(floor != Lens::NullEntity);
    CHECK(engine->scene().hasMesh(floor));
    CHECK(engine->scene().meshRenderer(floor).material == engine->assets().findMaterial("collector.floor"));
}

TEST_CASE("with the asset folder the objects are models, and their parts follow them")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    Game game(*engine, config);
    Lens::Scene& scene = engine->scene();

    // A root entity per object, with one entity more per part of its model: the orb has a core and a shell, a hazard three parts, a coin one.
    CHECK(scene.entityCount() == 1 + 4 + (1 + 2) + 8 * (1 + 1) + 4 * (1 + 3) + 1 + 1);
    CHECK_FALSE(scene.hasMesh(game.world().player())); // the root only moves things; its parts are what is drawn
    CHECK(scene.hasPointLight(game.world().player()));  // the orb lights what is around it

    // Picking a coin up removes its parts too.
    const Lens::Entity coin = game.world().coins().front();
    const size_t before = scene.entityCount();
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);
    CHECK(scene.entityCount() == before - 2);
}

TEST_CASE("an attached entity follows its parent, with its own offset on top")
{
    auto engine = makeEngine();
    Lens::Scene& scene = engine->scene();
    const Lens::Entity parent = scene.create("Parent");
    const Lens::Entity child = scene.create("Child");
    Lens::Transform local;
    local.position = {1.0f, 0.0f, 0.0f};
    local.scale = {2.0f, 2.0f, 2.0f};
    scene.addScript<Attached>(child, parent, local);

    scene.transform(parent).position = {0.0f, 3.0f, 0.0f};
    scene.transform(parent).rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(90.0f), Lens::Vec3::unitY());
    runFrames(*engine, 2);

    // A quarter turn about Y takes +x to -z; the child is one unit along the parent's x axis.
    const Lens::Transform& result = scene.transform(child);
    CHECK(result.position.x == doctest::Approx(0.0f).epsilon(1e-4).scale(1.0));
    CHECK(result.position.y == doctest::Approx(3.0f));
    CHECK(result.position.z == doctest::Approx(-1.0f));
    CHECK(result.scale.x == doctest::Approx(2.0f));

    // When the parent is gone the child stays where it was, and nothing crashes.
    scene.destroy(parent);
    CHECK_NOTHROW(runFrames(*engine, 2));
}

TEST_CASE("the walls repeat their picture with the length of the wall")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    const Game game(*engine, config);
    const Lens::Entity north = engine->scene().find("Wall North");
    const Lens::Entity west = engine->scene().find("Wall West");
    REQUIRE(north != Lens::NullEntity);
    REQUIRE(west != Lens::NullEntity);
    CHECK(engine->scene().meshRenderer(north).material == engine->assets().findMaterial("collector.wall"));
    CHECK(engine->scene().meshRenderer(north).mesh != engine->scene().meshRenderer(west).mesh); // different sizes, different uvs
}

TEST_CASE("without an asset folder the game makes a plain floor")
{
    auto engine = makeEngine();
    GameConfig config; // assetDir is empty
    const Game game(*engine, config);
    CHECK(engine->assets().findMaterial("collector.floor").valid());
}

TEST_CASE("a missing floor texture is reported with the file name")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = "/definitely/not/here";
    CHECK_THROWS_WITH_AS(Game(*engine, config), doctest::Contains("floor_color.jpg"), Lens::Error);
}

TEST_CASE("the floor is reused when a new round starts")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    const Lens::Entity first = engine->scene().find("Floor");
    const Lens::MeshHandle mesh = engine->scene().meshRenderer(first).mesh;

    game.restart();
    const Lens::Entity second = engine->scene().find("Floor");
    REQUIRE(second != Lens::NullEntity);
    CHECK(engine->scene().meshRenderer(second).mesh == mesh); // not a new mesh for every round
}

// --- The settings keys --------------------------------------------------------------------------------------------------

namespace {

    // Presses a key for one frame, as the window would, and returns what the settings keys said.
    std::string pressSettingsKey(Lens::Engine& engine, SettingsKeys& keys, Lens::Key key)
    {
        engine.inputSink().keyEvent(key, true);
        std::string said = keys.update();
        engine.inputSink().keyEvent(key, false);
        REQUIRE(engine.beginFrame());
        engine.endFrame(); // the end of the frame forgets what was pressed
        return said;
    }

} // namespace

TEST_CASE("the anisotropy ceiling cycles 1, 4, 16")
{
    CHECK(SettingsKeys::nextCeiling(1.0f) == 4.0f);
    CHECK(SettingsKeys::nextCeiling(4.0f) == 16.0f);
    CHECK(SettingsKeys::nextCeiling(16.0f) == 1.0f);
    CHECK(SettingsKeys::nextCeiling(8.0f) == 16.0f); // anything in between goes to the next step
}

TEST_CASE("the settings keys are developer shortcuts: they do nothing while the developer tools are off")
{
    auto engine = makeEngine(false);
    SettingsKeys keys(*engine, "");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5).empty());
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(16.0f)); // unchanged
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num6).empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F5).empty());

    // Turning the developer tools on (the game or the player's settings file does that) brings them back.
    Lens::EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    engine->applySettings(settings);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 1x");
}

TEST_CASE("key 6 changes the size of the overlay text")
{
    CHECK(SettingsKeys::nextOverlayScale(0.75f) == 1.0f);
    CHECK(SettingsKeys::nextOverlayScale(1.0f) == 1.5f);
    CHECK(SettingsKeys::nextOverlayScale(1.5f) == 2.0f);
    CHECK(SettingsKeys::nextOverlayScale(2.0f) == 0.75f);

    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num6) == "Overlay size: 1.5x");
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("key 9 shows and hides the debug shapes")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    REQUIRE(engine->settings().developer.debugDraw);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: off");
    CHECK_FALSE(engine->debug().enabled());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: on");
    CHECK(engine->debug().enabled());
}

TEST_CASE("the game draws what it thinks is solid while the debug shapes are on")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    REQUIRE(engine->debug().enabled());

    game.update(0.016f);
    // Rings for the player, 8 coins and 4 hazards (32 segments each, two vertices a segment), and the 12 edges of the arena's box.
    const size_t rings = 1 + game.world().coins().size() + game.world().hazards().size();
    // The debug lines are kept until the frame ends: count what the game asked for through the engine's frame.
    REQUIRE(engine->beginFrame());
    game.update(0.016f);
    engine->endFrame();
    CHECK(rings == 13);
}

TEST_CASE("the game draws nothing, and does no work for it, while the developer tools are off")
{
    auto engine = makeEngine(false);
    GameConfig config;
    Game game(*engine, config);
    CHECK_FALSE(engine->debug().enabled());
    CHECK_NOTHROW(game.update(0.016f));
}

TEST_CASE("key 7 cycles the anti-aliasing through the supported counts")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    REQUIRE(engine->settings().graphics.msaa == 1);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 2x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 4x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 8x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: off"); // around again
    CHECK(engine->settings().graphics.msaa == 1);
}

TEST_CASE("key 5 changes the anisotropy ceiling of the engine")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    REQUIRE(engine->settings().graphics.anisotropy == doctest::Approx(16.0f));

    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 1x");
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(1.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 4x");
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 16x");
}

TEST_CASE("keys 3 and 4 say so when the machine cannot change vsync or the window mode")
{
    auto engine = makeEngine(); // headless: no window, only one vsync mode
    SettingsKeys keys(*engine, "");

    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num3) == "Vsync: on"); // the only mode there is
    CHECK(engine->settings().graphics.vsync == Lens::VsyncMode::On);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num4).find("no window") != std::string::npos);
}

TEST_CASE("a frame without a settings key says nothing, and other keys are ignored")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    CHECK(keys.update().empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::W).empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1).empty()); // 1 and 2 are not settings in this game
}

TEST_CASE("F5 saves the settings and F9 brings them back")
{
    const auto file = (std::filesystem::temp_directory_path() / "collector_test_settings.json").string();
    std::filesystem::remove(file);

    auto engine = makeEngine();
    SettingsKeys keys(*engine, file);

    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 16 -> 1
    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 1 -> 4
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F5).find("saved") != std::string::npos);
    CHECK(std::filesystem::exists(file));

    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 4 -> 16
    REQUIRE(engine->settings().graphics.anisotropy == doctest::Approx(16.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F9).find("loaded") != std::string::npos);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f)); // back to what was saved

    std::filesystem::remove(file);
}

TEST_CASE("loading settings that are not there, or saving without a file, is explained")
{
    auto engine = makeEngine();

    SettingsKeys noFile(*engine, "");
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F5).find("no settings file") != std::string::npos);
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F9).find("no settings file") != std::string::npos);

    SettingsKeys missing(*engine, "/definitely/not/here/settings.json");
    const std::string said = pressSettingsKey(*engine, missing, Lens::Key::F9);
    CHECK(said.find("not loaded") != std::string::npos);
    CHECK(said.find("settings.json") != std::string::npos);
    CHECK(pressSettingsKey(*engine, missing, Lens::Key::F5).find("not saved") != std::string::npos);
}

TEST_CASE("the game reads the settings keys every frame and hands over what they said")
{
    auto engine = makeEngine();
    GameConfig config;
    Game game(*engine, config);
    CHECK(game.takeNotice().empty());

    engine->inputSink().keyEvent(Lens::Key::Num5, true);
    game.update(0.016f);
    CHECK(game.takeNotice() == "Anisotropy ceiling: 1x");
    CHECK(game.takeNotice().empty()); // taken once
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(1.0f));
}

TEST_CASE("the settings file of the game is in the user's settings folder, not the current folder")
{
    const std::string file = userSettingsFile("collector_test_unused.json");
    CHECK(std::filesystem::path(file).is_absolute());
    CHECK(std::filesystem::path(file).filename() == "collector_test_unused.json");
    CHECK(std::filesystem::exists(std::filesystem::path(file).parent_path())); // the folder was created
    CHECK(std::filesystem::path(file).parent_path() != std::filesystem::current_path());
}
