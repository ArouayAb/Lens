#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/core/Math.hpp>

namespace Lens {

    // A line from a point in a direction. `direction` must have length 1 (rays that come from Physics::screenRay do).
    struct Ray {
        Vec3 origin;
        Vec3 direction{0.0f, 0.0f, -1.0f};
    };

    // Where a ray or a moving sphere met something.
    struct RayHit {
        EntityId entity;       // the entity whose collider it was
        Vec3 point;            // the place of the touch, in the world
        Vec3 normal;           // the way the surface faces there (length 1), away from the collider
        float distance{0.0f};  // how far along the ray (for a sphere: how far the sphere could go) before it touched; 0 if it started inside or touching
    };

    // What a moved character ran into (see Physics::move).
    struct MoveResult {
        Vec3 position;               // where the entity is now, in the world
        Vec3 moved;                  // how far it really moved, in the world: less than asked when something was in the way
        bool collided{false};        // it touched something solid, so it did not get all the way or was pushed aside
        bool grounded{false};        // it touched something that faces up (a normal that is more up than sideways): it stands on it
        Vec3 normal{0.0f, 1.0f, 0.0f}; // the way the last thing it touched faces
        EntityId entity;             // the last thing it touched
        int contacts{0};             // how many times it touched something while moving (it slides along a corner in two)
    };

    // Asking the scene what is where, and moving a character that must not go through walls. It uses the colliders of the entities (see Collider) in the state
    // they are in now: there is no simulation, nothing moves by itself.
    //
    //     Lens::RayHit hit;
    //     if (engine->physics().raycast({eye, forward}, 50.0f, /*mask*/ ~0u, &hit)) { ... hit.entity is what you are looking at ... }
    //     engine->physics().move(player, velocity * dt);       // slides along walls
    //
    // Queries look at a group of colliders through `mask` (bits of Collider::layer). Rays, sphere casts and `move` pass through triggers; the overlap tests find
    // triggers too (they are what a coin or a zone is for). `capacity` and the numbers returned work the same everywhere: the functions write at most `capacity`
    // results and return how many there are in all, so a result bigger than `capacity` is seen.
    class Physics {
    public:
        // The nearest solid thing along the ray within `maxDistance`. A ray that starts inside a collider hits it at distance 0.
        [[nodiscard]] virtual bool raycast(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hit) const = 0;
        // Everything the ray goes through within `maxDistance`, nearest first. Returns how many there are.
        [[nodiscard]] virtual size_t raycastAll(const Ray& ray, float maxDistance, uint32_t mask, RayHit* hits, size_t capacity) const = 0;
        // A sphere moved along a direction (of length 1): the first solid thing it meets. How wide something can pass, whether a step is free. `hit->distance` is how
        // far the middle of the sphere can go.
        [[nodiscard]] virtual bool sphereCast(const Vec3& origin, float radius, const Vec3& direction, float maxDistance, uint32_t mask, RayHit* hit) const = 0;

        // The entities whose colliders touch a shape (touching counts): a sphere, a box (`box` says where its middle is and how it is turned; its scale multiplies
        // `halfExtents`) or a capsule (the two ends of its middle line, and the radius). Solid colliders and triggers alike.
        [[nodiscard]] virtual size_t overlapSphere(const Vec3& center, float radius, uint32_t mask, EntityId* out, size_t capacity) const = 0;
        [[nodiscard]] virtual size_t overlapBox(const Transform& box, const Vec3& halfExtents, uint32_t mask, EntityId* out, size_t capacity) const = 0;
        [[nodiscard]] virtual size_t overlapCapsule(const Vec3& from, const Vec3& to, float radius, uint32_t mask, EntityId* out, size_t capacity) const = 0;
        // Whether the colliders of two entities touch, whatever their layers say. False if either has none or does not exist.
        [[nodiscard]] virtual bool overlaps(EntityId first, EntityId second) const = 0;

        // The ray from the camera through a point of the screen, in screen units like the canvas's (see Canvas::size; the point of the mouse is Input::mousePosition
        // divided by Window::contentScale). False without an active camera. For picking things with the mouse: `raycast(ray, ...)`.
        [[nodiscard]] virtual bool screenRay(const Vec2& screenPoint, Ray* ray) const = 0;

        // Moves an entity by `motion` (a distance in the world, not a speed: multiply by the frame time yourself) and slides it along what is in the way, like a
        // character that walks into a wall and goes on along it. The entity needs a sphere or capsule collider; it is stopped by solid colliders (not triggers) in
        // the groups of its collider's mask, other than its own and those of the entities below it, and if it starts inside something it is pushed out. The entity's
        // position is changed (through its parent, if it has one). Returns false, and sets Lens::lastError(), for an entity without a suitable collider.
        virtual bool move(EntityId entity, const Vec3& motion, MoveResult* result) = 0;

    protected:
        ~Physics() = default; // owned by the Engine
    };

} // Lens
