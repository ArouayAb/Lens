#pragma once

#include <lens/scene/Physics.hpp>
#include <lens/core/Immovable.hpp>
#include <map>
#include <utility>
#include <vector>
#include "engine/canvas/CanvasImpl.hpp"
#include "engine/physics/PhysicsShapes.hpp"
#include "engine/physics/RigidBodyWorld.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // The Physics interface over the colliders of a scene: it gathers them (placed in the world by their entities' world matrices) whenever it is asked, so it is
    // always about the scene as it is now, and keeps nothing between questions but who touched whom last frame (for the events). It looks at every collider
    // for every question, with the box around each as a quick first test: that is as fast as it needs to be for the hundreds of colliders of a small game, and
    // the place to add a grid or a tree if a measurement ever asks for one.
    class PhysicsImpl final : public Physics, Immovable {
    public:
        // The scene, the canvas (for the size of the screen, for screenRay) and the simulation of the rigid bodies must outlive this.
        PhysicsImpl(SceneImpl& scene, const CanvasImpl& canvas, RigidBodyWorld& bodies) : scene_(scene), canvas_(canvas), bodies_(bodies) {}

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
        void setGravity(const Vec3& gravity) override;
        Vec3 gravity() const override;
        bool addForce(EntityId entity, const Vec3& force) override;
        bool addImpulse(EntityId entity, const Vec3& impulse) override;
        bool addTorque(EntityId entity, const Vec3& torque) override;
        bool setVelocity(EntityId entity, const Vec3& velocity) override;
        Vec3 velocity(EntityId entity) const override;
        bool setAngularVelocity(EntityId entity, const Vec3& spin) override;
        Vec3 angularVelocity(EntityId entity) const override;
        bool isSleeping(EntityId entity) const override;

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
            bool dynamicBody{false}; // the entity is a dynamic rigid body: the simulation pushes it, so a character is not stopped by it
        };
        enum class Touch { Enter, Stay, Exit };
        struct Event {
            EntityId self;
            EntityId other;
            Touch touch;
            bool trigger;
        };

        // A pair of entities that touch, by their two ids (the smaller first), and whether it is a trigger touch.
        struct TouchingPair {
            uint32_t first;
            uint32_t second;
            bool trigger;
        };
        [[nodiscard]] static bool comesBefore(const TouchingPair& a, const TouchingPair& b) { return a.first != b.first ? a.first < b.first : a.second < b.second; }

        [[nodiscard]] std::vector<Item> gather() const;
        // The same, into a list that keeps its room from one call to the next (the events are updated every frame, and a list that is made again every frame is an allocation for each time it grows).
        void gatherInto(std::vector<Item>& items) const;
        template <typename Visit>
        void forEachCollider(uint32_t layers, Visit&& visit) const; // the colliders in these layers, placed in the world, without making a list of them
        [[nodiscard]] static bool seesEachOther(const Item& a, const Item& b);
        [[nodiscard]] size_t overlapping(const Shape& shape, uint32_t mask, EntityId* out, size_t capacity) const;
        void dispatch(const Event& event);

        ThreadGuard thread_; // moving comes from the thread that made the physics
        SceneImpl& scene_;
        const CanvasImpl& canvas_;
        RigidBodyWorld& bodies_;
        // The pairs that touched at the last update, sorted. A steady frame allocates nothing: these lists, and the ones below, keep their room.
        std::vector<TouchingPair> touching_;
        // What updateEvents works in, kept between frames for the same reason.
        std::vector<TouchingPair> now_;
        std::vector<Item> items_;
        std::vector<size_t> withObject_;
        std::vector<Event> events_;
    };

} // Lens::Internal
