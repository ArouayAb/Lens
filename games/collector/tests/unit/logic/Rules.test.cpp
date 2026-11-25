// Tests of Collector's Rules.
#include <doctest/doctest.h>

#include "Rules.hpp"

using namespace Collector;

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
