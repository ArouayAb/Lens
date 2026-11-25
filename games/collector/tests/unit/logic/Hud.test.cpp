// Tests of Collector's Hud.
#include <doctest/doctest.h>

#include "Hud.hpp"

using namespace Collector;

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
