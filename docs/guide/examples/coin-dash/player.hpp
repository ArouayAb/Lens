#pragma once
#include <lens/lens.hpp>

// The thing the player steers. It keeps count of the coins it has touched.
class Player final : public Lens::Entity {
public:
    Player(Lens::ActionHandle moveX, Lens::ActionHandle moveY, float speed) : moveX_(moveX), moveY_(moveY), speed_(speed) {}

    void onUpdate() override;

    void addCoin() { ++coins_; }
    [[nodiscard]] int coins() const { return coins_; }

private:
    Lens::ActionHandle moveX_;
    Lens::ActionHandle moveY_;
    float speed_;
    int coins_{0};
};
