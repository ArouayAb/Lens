// Tests of Collector's Level.
#include <doctest/doctest.h>

#include "Level.hpp"

using namespace Collector;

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
