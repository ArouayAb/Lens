#include "Hud.hpp"

#include <algorithm>
#include <format>

namespace Collector {

    std::string formatStatus(const Rules& rules)
    {
        switch (rules.phase()) {
            case Phase::Playing:
                return std::format("Collector | Coins {}/{} | Lives {} | Time {:.1f}s", rules.coins(), rules.coinsToCollect(),
                                   rules.lives(), static_cast<double>(rules.timeLeft()));
            case Phase::Won:
                return std::format("Collector | YOU WIN! {} points | R: play again", rules.points());
            case Phase::Lost:
                return std::format("Collector | GAME OVER ({}) | {} points | R: try again",
                                   rules.lossReason() == LossReason::TimeUp ? "time is up" : "out of lives", rules.points());
        }
        return {};
    }

    namespace {

        constexpr float barHeight = 48.0f;
        constexpr float margin = 18.0f;
        constexpr float barTextSize = 26.0f;
        constexpr float lowTime = 10.0f; // seconds left when the clock turns red

        const Lens::Color gold = Lens::Color::fromHex(0xFFC83C);
        const Lens::Color white = Lens::Color::fromHex(0xF4F4F4);
        const Lens::Color red = Lens::Color::fromHex(0xFF5A4A);

    } // namespace

    HudLayout layoutHud(const Rules& rules, const Lens::Size& screen)
    {
        HudLayout hud;
        const float textTop = (barHeight - barTextSize) * 0.5f - 2.0f;

        hud.rects.push_back({{0.0f, 0.0f, screen.width, barHeight}, Lens::Color{0.0f, 0.0f, 0.0f, 0.5f}});
        hud.texts.push_back({{margin, textTop}, std::format("Coins {}/{}", rules.coins(), rules.coinsToCollect()), {.size = barTextSize, .color = gold}});
        // The lives flash while the player is protected after a hit.
        const bool flash = rules.invulnerable() && static_cast<int>(rules.elapsed() * 8.0f) % 2 == 0;
        hud.texts.push_back({{screen.width * 0.5f, textTop}, std::format("Lives {}", rules.lives()),
                             {.size = barTextSize, .color = flash ? white : red, .align = Lens::TextAlign::Center}});
        const bool urgent = rules.isPlaying() && rules.timeLeft() < lowTime;
        hud.texts.push_back({{screen.width - margin, textTop}, std::format("Time {:.1f}", static_cast<double>(std::max(rules.timeLeft(), 0.0f))),
                             {.size = barTextSize, .color = urgent ? red : white, .align = Lens::TextAlign::Right}});

        if (rules.phase() == Phase::Playing) return hud;

        // The round is over: the game is dimmed, and the result is in the middle.
        hud.rects.push_back({{0.0f, barHeight, screen.width, screen.height - barHeight}, Lens::Color{0.0f, 0.0f, 0.0f, 0.55f}});
        const float middle = screen.width * 0.5f;
        const float top = screen.height * 0.34f;
        const bool won = rules.phase() == Phase::Won;
        hud.texts.push_back({{middle, top}, won ? "YOU WIN!" : "GAME OVER", {.size = 72.0f, .color = won ? gold : red, .align = Lens::TextAlign::Center}});
        std::string detail = std::format("{} points", rules.points());
        if (!won) detail += rules.lossReason() == LossReason::TimeUp ? "  (time is up)" : "  (out of lives)";
        hud.texts.push_back({{middle, top + 90.0f}, detail, {.size = 30.0f, .color = white, .align = Lens::TextAlign::Center}});
        hud.texts.push_back({{middle, top + 140.0f}, won ? "Press R to play again" : "Press R to try again",
                             {.size = 24.0f, .color = Lens::Color::fromHex(0xB8C4D8), .align = Lens::TextAlign::Center}});
        return hud;
    }

    HudText layoutNotice(const std::string& notice, const Lens::Size& screen)
    {
        constexpr float size = 18.0f;
        return {{margin, screen.height - margin - size}, notice, {.size = size, .color = Lens::Color::fromHex(0xFFE08A)}};
    }

} // Collector
