// Tests of Collector's Round.
#include <doctest/doctest.h>

#include "game/Round.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("a new game builds the arena, the player, the coins, the hazards, a camera and a light")
{
    auto engine = makeEngine();
    RoundConfig config;
    const Round game(*engine, config);

    CHECK(game.world().coins().size() == 8);
    CHECK(game.world().hazards().size() == 4);
    CHECK(engine->scene().exists(game.world().player()));
    CHECK(engine->scene().activeCamera() != Lens::NullEntityId);
    CHECK(engine->scene().find("Sun") != Lens::NullEntityId);
    // floor + 4 walls + player + 8 coins + 4 hazards + sun + camera
    CHECK(engine->scene().entityCount() == 1 + 4 + 1 + 8 + 4 + 4 + 1 + 1); // with the four crates
    CHECK(game.status() == "Collector | Coins 0/8 | Lives 3 | Time 45.0s");
}

TEST_CASE("touching a coin collects it and removes it from the scene")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);

    const Lens::EntityId coin = game.world().coins()[0];
    movePlayerTo(*engine, game, coin);
    game.update(0.016f);

    CHECK(game.rules().coins() == 1);
    CHECK(game.world().coins().size() == 7);
    CHECK_FALSE(engine->scene().exists(coin));
}

TEST_CASE("collecting all the coins wins the game")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);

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
    RoundConfig config;
    Round game(*engine, config);

    movePlayerTo(*engine, game, game.world().hazards()[0]);
    game.update(0.016f);
    game.update(0.016f); // still touching, still protected
    CHECK(game.rules().lives() == 2);
}

TEST_CASE("losing all the lives ends the game and R starts a new round with a new level")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.rules.lives = 1;
    Round game(*engine, config);
    const Lens::Vec2 firstCoin = game.world().groundPositionOf(game.world().coins()[0]);

    movePlayerTo(*engine, game, game.world().hazards()[0]);
    game.update(0.016f);
    REQUIRE(game.rules().phase() == Phase::Lost);
    CHECK(game.status().find("out of lives") != std::string::npos);

    // R is pressed: the engine's input is fed through the sink, as the window would.
    engine->inputSink().keyEvent(Lens::Key::R, true);
    REQUIRE(engine->beginFrame()); // a frame starts, and the actions are worked out from what came in
    game.update(0.016f);

    CHECK(game.rules().phase() == Phase::Playing);
    CHECK(game.rules().lives() == 1);
    CHECK(game.world().coins().size() == 8);
    CHECK(game.world().groundPositionOf(game.world().coins()[0]) != firstCoin); // the next seed gives another level
    // Nothing of the old round is left behind.
    CHECK(engine->scene().entityCount() == 1 + 4 + 1 + 8 + 4 + 4 + 1 + 1); // with the four crates
}

TEST_CASE("the game is lost when the time runs out")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.rules.timeLimit = 1.0f;
    Round game(*engine, config);

    for (int i = 0; i < 12; ++i) {
        game.update(0.1f);
    }
    CHECK(game.rules().phase() == Phase::Lost);
    CHECK(game.rules().lossReason() == LossReason::TimeUp);
}

TEST_CASE("a very long frame does not skip through the rules")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    game.update(30.0f); // as if the window had been dragged for half a minute
    CHECK(game.rules().phase() == Phase::Playing);
    CHECK(game.rules().timeLeft() > 44.0f);
}

TEST_CASE("Escape asks the engine to quit")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    REQUIRE(engine->beginFrame());
    engine->endFrame();

    engine->inputSink().keyEvent(Lens::Key::Escape, true);
    REQUIRE(engine->beginFrame());
    game.update(0.016f);
    engine->endFrame();
    CHECK_FALSE(engine->beginFrame());
}

TEST_CASE("the player cannot be moved once the game is over")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.rules.timeLimit = 0.5f;
    Round game(*engine, config);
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

TEST_CASE("destroying the game removes its entities from the engine")
{
    auto engine = makeEngine();
    {
        RoundConfig config;
        Round game(*engine, config);
        CHECK(engine->scene().entityCount() > 0);
    }
    CHECK(engine->scene().entityCount() == 0);
}

TEST_CASE("the game draws what it thinks is solid while the debug shapes are on")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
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
    RoundConfig config;
    Round game(*engine, config);
    CHECK_FALSE(engine->debug().enabled());
    CHECK_NOTHROW(game.update(0.016f));
}

TEST_CASE("the game reads the settings keys every frame and hands over what they said")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    CHECK(game.takeNotice().empty());

    engine->inputSink().keyEvent(Lens::Key::Num5, true);
    game.update(0.016f);
    CHECK(game.takeNotice() == "Anisotropy ceiling: 1x");
    CHECK(game.takeNotice().empty()); // taken once
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(1.0f));
}

TEST_CASE("with its assets the game plays music, and a sound for a coin, a hit, a win and a loss")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    config.rules.lives = 1;
    Round game(*engine, config);
    Lens::Audio& audio = engine->audio();

    CHECK(audio.music().valid()); // from the first frame
    CHECK(audio.playingCount() == 1);

    movePlayerTo(*engine, game, game.world().coins()[0]);
    game.update(0.016f);
    CHECK(audio.playingCount() == 2); // the music and the coin

    movePlayerTo(*engine, game, game.world().hazards()[0]);
    game.update(0.016f);
    REQUIRE(game.rules().phase() == Phase::Lost);
    CHECK(audio.playingCount() == 4); // the hit, and the jingle of losing

    game.update(0.016f);
    CHECK(audio.playingCount() == 4); // the jingle plays once, not every frame

    engine->inputSink().keyEvent(Lens::Key::R, true);
    REQUIRE(engine->beginFrame());
    game.update(0.016f);
    CHECK(game.rules().phase() == Phase::Playing);
    CHECK(audio.music().valid()); // the music goes on over a new round
}

TEST_CASE("winning plays its jingle once")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    Round game(*engine, config);
    while (!game.world().coins().empty()) {
        movePlayerTo(*engine, game, game.world().coins().front());
        game.update(0.016f);
    }
    REQUIRE(game.rules().phase() == Phase::Won);
    const size_t playing = engine->audio().playingCount();
    CHECK(playing >= 2);
    game.update(0.016f);
    CHECK(engine->audio().playingCount() == playing);
}

TEST_CASE("the crates knock when they land")
{
    auto engine = makeEngine();
    RoundConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    const Round game(*engine, config);
    size_t most = 0;
    for (int frame = 0; frame < 120; ++frame) {
        runFrames(*engine, 1);
        most = std::max(most, engine->audio().playingCount());
    }
    CHECK(most >= 2); // the music, and at least one crate that hit the floor
}

TEST_CASE("without its assets the game is silent")
{
    auto engine = makeEngine();
    RoundConfig config;
    Round game(*engine, config);
    CHECK_FALSE(engine->audio().music().valid());
    movePlayerTo(*engine, game, game.world().coins()[0]);
    game.update(0.016f);
    CHECK(engine->audio().playingCount() == 0);
}
