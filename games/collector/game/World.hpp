#pragma once

#include <lens/lens.hpp>
#include <array>
#include <map>
#include <unordered_map>
#include <vector>
#include "Behaviours.hpp"
#include "Level.hpp"
#include "Palette.hpp"
#include "Sounds.hpp"

namespace Collector {

    // The entities of one round: the arena, the player, the coins, the hazards, the camera and the light.
    // It builds them from a LevelLayout, remembers which entity is which, and removes them all again for a new round.
    // It does not decide anything about the rules.
    class World {
    public:
        // Sizes shared with the rules of collision.
        static constexpr float playerRadius = 0.4f;
        static constexpr float coinRadius = 0.35f;
        static constexpr float hazardRadius = 0.5f;

        // The air of the arena: a haze the colour of the sky's horizon, thicker near the floor, that softens the far side. A world sets it the first time it is built, and then leaves it as the player
        // has it (the fog key, see SettingsKeys, turns it off and on, and a new round does not bring it back).
        [[nodiscard]] static Lens::Fog arenaFog();

        // The crates knock with `sounds` (a game without sounds passes none).
        World(Lens::Engine& engine, const Palette& palette, const Sounds& sounds = {});
        ~World();
        World(const World&) = delete;
        World& operator=(const World&) = delete;

        // Replaces everything with a new round built from `layout`.
        void build(const LevelLayout& layout);

        // Removes every entity this world created.
        void clear();

        [[nodiscard]] Lens::EntityId player() const { return player_; }
        [[nodiscard]] const std::vector<Lens::EntityId>& coins() const { return coins_; }
        [[nodiscard]] const std::vector<Lens::EntityId>& hazards() const { return hazards_; }

        // Where something is on the ground.
        [[nodiscard]] Lens::Vec2 groundPositionOf(Lens::EntityId entity) const;

        // Removes one coin (it was picked up).
        void removeCoin(size_t index);

        // Lets the keys move the player, or not.
        void setPlayerControlled(bool controlled);

        // Changes the player's colour. Does nothing if it is already that colour.
        void setPlayerMaterial(Lens::MaterialHandle material);

    private:
        bool fogSet_{false}; // the first build has set the fog
        Lens::EntityId spawn(const char* name, const Lens::Vec3& position, const Lens::Vec3& scale, Lens::MaterialHandle material);
        // A wall: a box whose picture repeats every Palette::wallTileSize units, so a long wall shows more stones, not bigger ones.
        // A sphere collider of this radius in the world, whatever the scale of the entity is.
        void addSphereCollider(Lens::EntityId entity, float radius, bool trigger, uint32_t layer, uint32_t mask);
        Lens::EntityId spawnWall(const char* name, const Lens::Vec3& position, const Lens::Vec3& size);
        // Places a model as a game object: an entity to move (give it behaviour and lights) with the parts of the model following it. `scale` sizes
        // the model. Without a model (no asset folder) it is a cube with the fallback material instead, `fallbackScale` big. `body` receives the
        // entity of the first part (or the object itself), the one whose material a game may change.
        Lens::EntityId spawnObject(const char* name, Lens::ModelHandle model, const Lens::Vec3& position, float scale,
                                 Lens::MaterialHandle fallbackMaterial, float fallbackScale, Lens::EntityId* body = nullptr);
        void buildArena(float halfExtent);
        // A flat square for the floor whose picture repeats every Palette::floorTileSize units. One mesh is made per
        // arena size and reused for the next rounds, because assets are only freed with the engine.
        Lens::MeshHandle floorMesh(float halfExtent);

        Lens::Engine& engine_;
        Palette palette_;
        Sounds sounds_;

        std::vector<Lens::EntityId> spawned_; // everything, so clear() can remove it
        Lens::EntityId player_{Lens::NullEntityId};
        std::vector<Lens::EntityId> coins_;
        std::vector<Lens::EntityId> hazards_;
        PlayerController* playerController_{nullptr}; // owned by the engine; valid while the player entity exists
        Lens::MaterialHandle playerMaterial_;
        Lens::EntityId playerBody_{Lens::NullEntityId}; // the part of the player that changes colour (the player itself without a model)
        Lens::MeshHandle playerBodyMesh_;
        std::map<std::array<float, 3>, Lens::MeshHandle> wallMeshes_; // one per wall size, because assets are only freed with the engine
        Lens::MeshHandle floorMesh_;
        float floorHalfExtent_{0.0f};
    };

} // Collector
