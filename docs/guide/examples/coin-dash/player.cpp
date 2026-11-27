#include "player.hpp"

void Player::onUpdate()
{
    // Two axes as one direction, never longer than 1, so going diagonally is not faster.
    const Lens::Vec2 direction = actions().vector(moveX_, moveY_);
    const float step = speed_ * static_cast<float>(deltaTime());   // a distance, not a speed: physics().move wants how far to go

    // Slides along the walls instead of stopping dead. The entity has a sphere collider, which move() needs.
    physics().move(id(), {direction.x * step, 0.0f, direction.y * step}, nullptr);
}

// No LENS_ENTITY here: the Game makes the Player from code, with its actions. (Only types made from a scene file need a name.)
