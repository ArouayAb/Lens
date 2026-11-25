#include "Rules.hpp"

#include <algorithm>
#include <cmath>

namespace Collector {

    Rules::Rules(const RulesConfig& config) : config_(config)
    {
        restart();
    }

    void Rules::restart()
    {
        phase_ = Phase::Playing;
        lossReason_ = LossReason::None;
        coins_ = 0;
        lives_ = config_.lives;
        timeLeft_ = config_.timeLimit;
        elapsed_ = 0.0f;
        invulnerableLeft_ = 0.0f;
    }

    void Rules::tick(float deltaTime)
    {
        if (phase_ != Phase::Playing) {
            return;
        }
        elapsed_ += deltaTime;
        invulnerableLeft_ = std::max(0.0f, invulnerableLeft_ - deltaTime);
        timeLeft_ = std::max(0.0f, timeLeft_ - deltaTime);
        if (timeLeft_ <= 0.0f) {
            phase_ = Phase::Lost;
            lossReason_ = LossReason::TimeUp;
        }
    }

    bool Rules::collectCoin()
    {
        if (phase_ != Phase::Playing) {
            return false;
        }
        ++coins_;
        if (coins_ >= config_.coinsToCollect) {
            phase_ = Phase::Won;
        }
        return true;
    }

    bool Rules::hit()
    {
        if (phase_ != Phase::Playing || invulnerable()) {
            return false;
        }
        --lives_;
        invulnerableLeft_ = config_.invulnerableFor;
        if (lives_ <= 0) {
            phase_ = Phase::Lost;
            lossReason_ = LossReason::OutOfLives;
        }
        return true;
    }

    int Rules::points() const
    {
        int total = coins_ * config_.pointsPerCoin;
        if (phase_ == Phase::Won) {
            total += static_cast<int>(std::ceil(timeLeft_)) * config_.pointsPerSecondLeft;
        }
        return total;
    }

} // Collector
