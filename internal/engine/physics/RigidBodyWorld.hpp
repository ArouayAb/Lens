#pragma once

#include <lens/scene/Components.hpp>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    // The simulation of the rigid bodies of a scene, with Jolt Physics behind it (nothing of Jolt is visible outside RigidBodyWorld.cpp). The entities stay the truth:
    // a body is made for every entity that has a RigidBody and a Collider, from the entity's world place and scale, and a dynamic body's place is written back to the
    // entity's Transform, so rays, overlaps, events and drawing all see it where it is.
    //
    // Bodies are made, remade and removed by looking at the scene before every step (reconcile): an entity that got a RigidBody has one at the next step, one that is
    // destroyed, or lost its RigidBody or Collider, or got a parent while dynamic, loses it, and one whose RigidBody, Collider or scale changed gets a new one.
    //
    // Everything is called from the thread that made the engine. The simulation runs its jobs on worker threads too, when it is given any (setThreads): they run Jolt's own code and never anything
    // of the entities' or the game's (no listener is registered), and the step returns only when they are all done.
    class RigidBodyWorld : Immovable {
    public:
        explicit RigidBodyWorld(SceneImpl& scene);
        ~RigidBodyWorld();

        // How many threads the simulation uses: the one that steps, and that many minus one workers. 1 (what a world starts with) is the stepping thread alone. It may be changed between steps, and
        // starts or stops the workers when it does. The results do not depend on it (they are the same bodies in the same places; there is a test for it).
        void setThreads(int threads);
        [[nodiscard]] int threads() const;

        // How many bodies the simulation can hold (4096 until it is told). Changing it makes the simulation again: the bodies are made again at the next step from where their entities are, and
        // their speeds are lost. The same number does nothing.
        void setMaxBodies(int maxBodies);
        [[nodiscard]] int maxBodies() const;

        // One step of the simulation, of `seconds`: what the entities say goes in (a kinematic body is moved to its entity's place, a dynamic one whose entity was moved
        // by hand is put there), Jolt simulates, and the places of the dynamic bodies are remembered as the new state.
        void step(double seconds);

        // The place a frame draws: every dynamic body at `alpha` (0 to 1) of the way from where it was at the last step but one to where it is now, written to its entity.
        // Without this a body would jump from one step to the next, and at a high framerate that is a stutter.
        void interpolate(float alpha);

        // Gravity, in metres per second squared.
        void setGravity(const Vec3& gravity);
        [[nodiscard]] Vec3 gravity() const;

        // Pushing a dynamic body, and reading it. They make the body first if the entity has just got one. They throw std::invalid_argument, with the reason, for an
        // entity that is not a dynamic body (or whose body could not be made).
        void addForce(EntityId entity, const Vec3& force);
        void addImpulse(EntityId entity, const Vec3& impulse);
        void addTorque(EntityId entity, const Vec3& torque);
        void setVelocity(EntityId entity, const Vec3& velocity);
        void setAngularVelocity(EntityId entity, const Vec3& spin);
        [[nodiscard]] Vec3 velocity(EntityId entity) const;        // zero for an entity with no body
        [[nodiscard]] Vec3 angularVelocity(EntityId entity) const;
        [[nodiscard]] bool isSleeping(EntityId entity) const;      // false for an entity with no body

        // How many bodies there are, and whether an entity has one.
        [[nodiscard]] size_t bodyCount() const;
        // How many of the dynamic bodies are awake: moving, or pushed lately. The others are asleep and cost almost nothing until something touches them.
        [[nodiscard]] size_t awakeBodyCount() const;
        [[nodiscard]] bool hasBody(EntityId entity) const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };

} // Lens::Internal
