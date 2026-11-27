#pragma once

namespace Collector {

    enum class Phase { Playing, Won, Lost };
    enum class LossReason { None, TimeUp, OutOfLives };

    struct RulesConfig {
        int coinsToCollect{8};
        float timeLimit{45.0f};        // seconds
        int lives{3};
        float invulnerableFor{1.5f};   // seconds of protection after being hit
        int pointsPerCoin{100};
        int pointsPerSecondLeft{10};   // bonus for winning with time to spare
    };

    // The rules of the game and nothing else: no entities, no graphics, no input. Time passes with tick(), and the
    // world tells the rules what happened (a coin was picked up, the player was hit). Because it knows nothing
    // about the engine, every rule can be tested with plain numbers.
    class Rules {
    public:
        explicit Rules(const RulesConfig& config = {});

        // Starts a new round.
        void restart();

        // Lets time pass. Only has an effect while playing.
        void tick(float deltaTime);

        // The player picked up a coin. Returns false if the game was already over.
        bool collectCoin();

        // The player touched a hazard. Returns true if it cost a life; false if the player was protected or the game
        // was over.
        bool hit();

        [[nodiscard]] Phase phase() const { return phase_; }
        [[nodiscard]] LossReason lossReason() const { return lossReason_; }
        [[nodiscard]] int coins() const { return coins_; }
        [[nodiscard]] int coinsToCollect() const { return config_.coinsToCollect; }
        [[nodiscard]] int lives() const { return lives_; }
        [[nodiscard]] float timeLeft() const { return timeLeft_; }
        [[nodiscard]] float elapsed() const { return elapsed_; }
        [[nodiscard]] bool invulnerable() const { return invulnerableLeft_ > 0.0f; }
        [[nodiscard]] bool isPlaying() const { return phase_ == Phase::Playing; }
        [[nodiscard]] int points() const;

    private:
        RulesConfig config_;
        Phase phase_{Phase::Playing};
        LossReason lossReason_{LossReason::None};
        int coins_{0};
        int lives_{0};
        float timeLeft_{0.0f};
        float elapsed_{0.0f};
        float invulnerableLeft_{0.0f};
    };

} // Collector
