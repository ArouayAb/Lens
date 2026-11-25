#pragma once

#include <lens/lens.hpp>
#include "Level.hpp"

// Scripts are how a game gives entities behaviour with the Lens API: each one is a small class with onStart and
// onUpdate, attached to an entity. Each script does one thing and knows nothing about the game's rules; the rules
// live in Game.

namespace Collector {

    // Longest time step a script will simulate. A frame that takes much longer (a window drag, a breakpoint) must not
    // make things jump through walls.
    inline constexpr float maxTimeStep = 0.05f;

    // The direction the player's keys ask for, on the ground plane: W/Up = away from the camera (-Z), S/Down = towards,
    // A/Left = -X, D/Right = +X. Length 0 when nothing is pressed, otherwise 1 (diagonals are not faster).
    [[nodiscard]] Lens::Vec2 readMoveDirection(const Lens::Input& input);

    // Moves the player with the keyboard, keeps it inside the arena and turns it to face where it goes.
    class PlayerController final : public Lens::Script {
    public:
        struct Config {
            float speed{7.0f};         // units per second
            float halfExtent{9.0f};    // the arena it must stay in
            float radius{0.4f};        // so its edge, not its centre, stops at the wall
            float turnRate{14.0f};     // how quickly it turns to face the movement (higher is snappier)
            float groundHeight{0.45f};
        };

        explicit PlayerController(const Config& config) : config_(config) {}

        // A disabled controller ignores the keys (after the game is over).
        void setEnabled(bool enabled) { enabled_ = enabled; }
        [[nodiscard]] bool enabled() const { return enabled_; }

        void onUpdate(Lens::ScriptContext& context) override;

    private:
        Config config_;
        bool enabled_{true};
    };

    // Spins an entity around the vertical axis and bobs it up and down. Used for the coins.
    class Spinner final : public Lens::Script {
    public:
        struct Config {
            float degreesPerSecond{120.0f};
            float bobHeight{0.15f};
            float bobSpeed{3.0f};       // radians per second
            float baseHeight{0.7f};
            float phase{0.0f};          // so coins do not all move in step
        };

        explicit Spinner(const Config& config) : config_(config) {}
        void onUpdate(Lens::ScriptContext& context) override;

    private:
        Config config_;
    };

    // Keeps an entity in place relative to another one: its transform is the other's, then `local` on top. Models are placed as one entity per part
    // (there is no parent and child in the scene yet), so the game moves one root entity and every part of the model follows it with this.
    class Attached final : public Lens::Script {
    public:
        Attached(Lens::Entity parent, const Lens::Transform& local) : parent_(parent), local_(local) {}
        void onUpdate(Lens::ScriptContext& context) override;

    private:
        Lens::Entity parent_;
        Lens::Transform local_;
    };

    // Slides an entity back and forth along a HazardPath.
    class Patrol final : public Lens::Script {
    public:
        Patrol(const HazardPath& path, float height) : path_(path), height_(height) {}
        void onUpdate(Lens::ScriptContext& context) override;

    private:
        HazardPath path_;
        float height_;
    };

    // Follows another entity from a fixed offset and keeps looking at it, easing into position instead of snapping.
    class ChaseCamera final : public Lens::Script {
    public:
        struct Config {
            Lens::Vec3 offset{0.0f, 11.0f, 8.0f};
            float stiffness{4.0f};   // higher follows more tightly
        };

        ChaseCamera(Lens::Entity target, const Config& config) : target_(target), config_(config) {}
        void onUpdate(Lens::ScriptContext& context) override;

    private:
        Lens::Entity target_;
        Config config_;
    };

} // Collector
