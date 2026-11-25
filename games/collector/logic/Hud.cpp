#include "Hud.hpp"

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

} // Collector
