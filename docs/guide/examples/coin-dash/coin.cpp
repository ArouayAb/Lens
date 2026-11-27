#include <lens/lens.hpp>

#include "player.hpp"

// A coin turns, and is collected when the player touches it. It is a trigger (see level building in game.cpp), so nothing is blocked:
// the engine only tells both entities that they began to overlap.
class Coin final : public Lens::Entity {
public:
    void onUpdate() override
    {
        const float angle = 120.0f * static_cast<float>(time());   // degrees a second, from the clock: the same time gives the same picture
        transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(angle), Lens::Vec3::unitY());
    }

    void onTriggerEnter(Lens::EntityId other) override
    {
        if (Player* player = scene().get<Player>(other)) {   // null if `other` is not a Player (a wall, say)
            player->addCoin();
            destroy();                                       // removed once every entity has run this frame
        }
    }
};
LENS_ENTITY(Coin);   // also usable from a scene file: { "type": "Coin" }
