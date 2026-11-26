#pragma once

#include <lens/Physics.hpp>
#include <lens/core/Immovable.hpp>
#include <map>
#include <utility>
#include <vector>
#include "engine/CanvasImpl.hpp"
#include "engine/PhysicsShapes.hpp"
#include "engine/SceneImpl.hpp"
#include "util/ThreadGuard.hpp"

namespace Lens::Internal {

    // The Physics interface over the colliders of a scene: it gathers them (placed in the world by their entities' world matrices) whenever it is asked, so it is
    // always about the scene as it is now, and keeps nothing between questions but who touched whom last frame (for the events). It looks at every collider
    // for every question, with the box around each as a quick first test: that is as fast as it needs to be for the hundreds of colliders of a small game, and
    // the place to add a grid or a tree if a measurement ever asks for one.
    class PhysicsImpl final : public Physics, Immovable {
    public:
        // The scene must outlive this. The canvas gives the size of the screen for screenRay.
        PhysicsImpl(SceneImpl& scene, const CanvasImpl& canvas) : scene_(scene), canvas_(canvas) {}

        // Once a frame, after the entities have run: finds which colliders touch which, and tells the entities (Entity::onTriggerEnter and the others).
        void updateEvents();

        // --- Physics interface --------------------------------------------------------------------------------
        bool raycast(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hit) const override;
        size_t raycastAll(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hits, size_t capacity) const override;
        bool sphereCast(const Vec3& origin, float radius, const Vec3& direction, float maxDistance, uint32_t mask, RayHit* hit) const override;
        size_t overlapSphere(const Vec3& center, float radius, uint32_t mask, EntityId* out, size_t capacity) const override;
        size_t overlapBox(const Transform& box, const Vec3& halfExtents, uint32_t mask, EntityId* out, size_t capacity) const override;
        size_t overlapCapsule(const Vec3& from, const Vec3& to, float radius, uint32_t mask, EntityId* out, size_t capacity) const override;
        bool overlaps(EntityId first, EntityId second) const override;
        bool screenRay(const Vec2& screenPoint, Ray* ray) const override;
        bool move(EntityId entity, const Vec3& motion, MoveResult* result) override;

    private:
        // A collider as it is placed in the world now.
        struct Item {
            EntityId entity;
            Shape shape;
            Aabb bounds;
            bool trigger{false};
            uint32_t layer{1};
            uint32_t mask{0xFFFFFFFFu};
            bool hasObject{false}; // the entity has an Entity object, which can be told what touched it
        };
        enum class Touch { Enter, Stay, Exit };
        struct Event {
            EntityId self;
            EntityId other;
            Touch touch;
            bool trigger;
        };

        [[nodiscard]] std::vector<Item> gather() const;
        [[nodiscard]] static bool seesEachOther(const Item& a, const Item& b);
        [[nodiscard]] size_t overlapping(const Shape& shape, uint32_t mask, EntityId* out, size_t capacity) const;
        void dispatch(const Event& event);

        ThreadGuard thread_; // moving comes from the thread that made the physics
        SceneImpl& scene_;
        const CanvasImpl& canvas_;
        // The pairs that touched at the last update, by the two ids (the smaller first), and whether it was a trigger touch.
        std::map<std::pair<uint32_t, uint32_t>, bool> touching_;
    };

} // Lens::Internal
