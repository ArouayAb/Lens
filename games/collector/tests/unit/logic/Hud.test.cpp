// Tests of Collector's Hud.
#include <doctest/doctest.h>

#include "Hud.hpp"
#include <string>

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

namespace {

    // The texts of a layout that say this.
    const HudText* find(const HudLayout& hud, const std::string& text)
    {
        for (const HudText& item : hud.texts) {
            if (item.text.find(text) != std::string::npos) return &item;
        }
        return nullptr;
    }

} // namespace

TEST_CASE("the bar shows the coins on the left, the lives in the middle and the time on the right, over a dimmed strip")
{
    Rules rules;
    rules.collectCoin();
    rules.collectCoin();
    const Lens::Size screen{1280.0f, 720.0f};
    const HudLayout hud = layoutHud(rules, screen);

    REQUIRE(hud.rects.size() == 1);
    CHECK(hud.rects[0].area.position == Lens::Vec2{0.0f, 0.0f});
    CHECK(hud.rects[0].area.size.width == 1280.0f); // across the whole screen
    CHECK(hud.rects[0].color.a > 0.0f);
    CHECK(hud.rects[0].color.a < 1.0f);             // the game shows through

    const HudText* coins = find(hud, "Coins 2/8");
    const HudText* lives = find(hud, "Lives 3");
    const HudText* time = find(hud, "Time 45.0");
    REQUIRE(coins != nullptr);
    REQUIRE(lives != nullptr);
    REQUIRE(time != nullptr);
    CHECK(coins->style.align == Lens::TextAlign::Left);
    CHECK(coins->position.x < 100.0f);
    CHECK(lives->style.align == Lens::TextAlign::Center);
    CHECK(lives->position.x == doctest::Approx(640.0f));
    CHECK(time->style.align == Lens::TextAlign::Right);
    CHECK(time->position.x > 1180.0f);
    CHECK(hud.texts.size() == 3); // nothing about the end of a round while it is on
}

TEST_CASE("the layout follows the size of the screen")
{
    Rules rules;
    const HudLayout narrow = layoutHud(rules, {640.0f, 360.0f});
    const HudLayout wide = layoutHud(rules, {1920.0f, 1080.0f});
    CHECK(narrow.rects[0].area.size.width == 640.0f);
    CHECK(wide.rects[0].area.size.width == 1920.0f);
    // The time stays the same distance from the right edge.
    CHECK(1920.0f - find(wide, "Time")->position.x == doctest::Approx(640.0f - find(narrow, "Time")->position.x));
}

TEST_CASE("the clock turns red when the time is low, and the lives flash after a hit")
{
    RulesConfig config;
    config.timeLimit = 5.0f;
    Rules rules(config);
    const HudLayout urgent = layoutHud(rules, {800, 600});
    const HudText* time = find(urgent, "Time");
    REQUIRE(time != nullptr);
    CHECK(time->style.color.r > time->style.color.g); // red: less green than red

    Rules calm;
    const HudLayout relaxed = layoutHud(calm, {800, 600});
    const HudText* calmTime = find(relaxed, "Time");
    REQUIRE(calmTime != nullptr);
    CHECK(calmTime->style.color.g == doctest::Approx(calmTime->style.color.r).epsilon(0.05)); // white

    Rules hit;
    hit.hit();
    hit.tick(0.01f);
    const HudLayout first = layoutHud(hit, {800, 600});
    const Lens::Color flashing = find(first, "Lives")->style.color;
    hit.tick(0.13f); // an eighth of a second later: the other half of the flash
    const HudLayout second = layoutHud(hit, {800, 600});
    const Lens::Color other = find(second, "Lives")->style.color;
    CHECK(flashing != other); // it changes from one moment to the next
}

TEST_CASE("when a round is won or lost the game is dimmed and the result, the points and what to press are in the middle")
{
    RulesConfig config;
    config.coinsToCollect = 1;
    Rules won(config);
    won.collectCoin();
    const HudLayout winning = layoutHud(won, {1280.0f, 720.0f});
    REQUIRE(winning.rects.size() == 2);
    CHECK(winning.rects[1].area.size.height > 600.0f); // everything under the bar
    REQUIRE(find(winning, "YOU WIN") != nullptr);
    CHECK(find(winning, "YOU WIN")->style.align == Lens::TextAlign::Center);
    CHECK(find(winning, "YOU WIN")->position.x == doctest::Approx(640.0f));
    CHECK(find(winning, "points") != nullptr);
    CHECK(find(winning, "play again") != nullptr);

    RulesConfig timed;
    timed.timeLimit = 1.0f;
    Rules timeUp(timed);
    timeUp.tick(2.0f);
    const HudLayout timeLost = layoutHud(timeUp, {1280.0f, 720.0f});
    CHECK(find(timeLost, "GAME OVER") != nullptr);
    CHECK(find(timeLost, "time is up") != nullptr);
    CHECK(find(timeLost, "try again") != nullptr);
    CHECK(find(timeLost, "Time 0.0") != nullptr); // never a negative time

    RulesConfig fragile;
    fragile.lives = 1;
    Rules out(fragile);
    out.hit();
    CHECK(find(layoutHud(out, {1280.0f, 720.0f}), "out of lives") != nullptr);
}

TEST_CASE("a notice is a line of text in the bottom left corner")
{
    const HudText notice = layoutNotice("Vsync: off", {1280.0f, 720.0f});
    CHECK(notice.text == "Vsync: off");
    CHECK(notice.position.x < 40.0f);
    CHECK(notice.position.y > 650.0f);
    CHECK(notice.position.y < 720.0f);
}
