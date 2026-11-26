#pragma once

#include <lens/lens.hpp>
#include "Level.hpp"

// Entity classes are how a game gives entities behaviour with the Lens API: each one is a small class with onStart and
// onUpdate hooks, attached to an entity. Each one does one thing and knows nothing about the game's rules; the rules
// live in Round.

namespace Collector {

    // Longest time step an entity will simulate. A frame that takes much longer (a window drag, a breakpoint) must not
    // make things jump through walls.
    inline constexpr float maxTimeStep = 0.05f;

    // The direction the player's move actions ask for, on the ground plane: -y is away from the camera (-Z), +x is +X. Length 0 when nothing is pressed, and no
    // more than 1 (diagonals are not faster).
    [[nodiscard]] Lens::Vec2 readMoveDirection(const Lens::Actions& actions, Lens::ActionHandle moveX, Lens::ActionHandle moveY);

    // Moves the player with what the move actions say (keys, stick, d-pad: whatever the player chose), keeps it inside the arena and turns it to face where it goes.
    class PlayerController final : public Lens::Entity {
    public:
        struct Config {
            float speed{7.0f};         // units per second
            float halfExtent{9.0f};    // the arena it must stay in
            float radius{0.4f};        // so its edge, not its centre, stops at the wall
            float turnRate{14.0f};     // how quickly it turns to face the movement (higher is snappier)
            float groundHeight{0.45f};
            Lens::ActionHandle moveX; // the actions it reads (see Controls)
            Lens::ActionHandle moveY;
        };

        explicit PlayerController(const Config& config) : config_(config) {}

        // A disabled controller ignores the player (after the game is over).
        void setEnabled(bool enabled) { enabled_ = enabled; }
        [[nodiscard]] bool enabled() const { return enabled_; }

        void onUpdate() override;

    private:
        Config config_;
        bool enabled_{true};
    };

    // Spins an entity around the vertical axis and bobs it up and down. Used for the coins.
    class Spinner final : public Lens::Entity {
    public:
        struct Config {
            float degreesPerSecond{120.0f};
            float bobHeight{0.15f};
            float bobSpeed{3.0f};       // radians per second
            float baseHeight{0.7f};
            float phase{0.0f};          // so coins do not all move in step
        };

        explicit Spinner(const Config& config) : config_(config) {}
        void onUpdate() override;

    private:
        Config config_;
    };

    // Slides an entity back and forth along a HazardPath.
    class Patrol final : public Lens::Entity {
    public:
        Patrol(const HazardPath& path, float height) : path_(path), height_(height) {}
        void onUpdate() override;

    private:
        HazardPath path_;
        float height_;
    };

    // Follows another entity from a fixed offset and keeps looking at it, easing into position instead of snapping.
    class ChaseCamera final : public Lens::Entity {
    public:
        struct Config {
            Lens::Vec3 offset{0.0f, 11.0f, 8.0f};
            float stiffness{4.0f};   // higher follows more tightly
        };

        ChaseCamera(Lens::EntityId target, const Config& config) : target_(target), config_(config) {}
        void onUpdate() override;

    private:
        Lens::EntityId target_;
        Config config_;
    };

} // Collector
