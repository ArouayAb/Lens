// Tests of PhysicsImpl: rays, sweeps and overlaps against the colliders of a scene, moving a character along walls, and the events when things touch.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "util/diagnostics/AllocationCounter.hpp"
#include "util/diagnostics/Errors.hpp"
#include "fixtures/NullWorld.hpp"
#include "engine/physics/PhysicsImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    struct Fixture {
        World world;
        CanvasImpl canvas{world.assets};
        RigidBodyWorld bodies{world.scene};
        PhysicsImpl physics{world.scene, canvas, bodies};

        EntityId add(const Vec3& position, const Collider& collider, const char* name = "Thing")
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = position;
            world.scene.setCollider(entity, collider);
            return entity;
        }
    };

    Collider box(const Vec3& half, bool trigger = false, uint32_t layer = 1, uint32_t mask = 0xFFFFFFFFu)
    {
        Collider collider;
        collider.shape = ColliderShape::Box;
        collider.size = half;
        collider.trigger = trigger;
        collider.layer = layer;
        collider.mask = mask;
        return collider;
    }

    Collider sphere(float radius, bool trigger = false, uint32_t layer = 1, uint32_t mask = 0xFFFFFFFFu)
    {
        Collider collider;
        collider.shape = ColliderShape::Sphere;
        collider.size = {radius, 0.0f, 0.0f};
        collider.trigger = trigger;
        collider.layer = layer;
        collider.mask = mask;
        return collider;
    }

    Collider capsule(float radius, float halfLength)
    {
        Collider collider;
        collider.shape = ColliderShape::Capsule;
        collider.size = {radius, halfLength, 0.0f};
        return collider;
    }

    // An entity that writes what touched it to a list.
    class Recorder final : public Entity {
    public:
        Recorder(std::vector<std::string>* log, std::string label) : log_(log), label_(std::move(label)) {}
        void onTriggerEnter(EntityId other) override { note("triggerEnter", other); }
        void onTriggerStay(EntityId other) override { note("triggerStay", other); }
        void onTriggerExit(EntityId other) override { note("triggerExit", other); }
        void onCollisionEnter(EntityId other) override { note("collisionEnter", other); }
        void onCollisionStay(EntityId other) override { note("collisionStay", other); }
        void onCollisionExit(EntityId other) override { note("collisionExit", other); }
        bool destroyOnTouch{false};

    private:
        void note(const char* what, EntityId other)
        {
            log_->push_back(label_ + " " + what + " " + std::to_string(other.id));
            if (destroyOnTouch) destroy();
        }
        std::vector<std::string>* log_;
        std::string label_;
    };

    // An entity that only counts what touches it, so that it allocates nothing itself (the Recorder builds a string for each event).
    class Tally final : public Entity {
    public:
        explicit Tally(int* events) : events_(events) {}
        void onCollisionEnter(EntityId) override { ++*events_; }
        void onCollisionStay(EntityId) override { ++*events_; }
        void onCollisionExit(EntityId) override { ++*events_; }

    private:
        int* events_;
    };

} // namespace

// --- Rays -----------------------------------------------------------------------------------------------------------

TEST_CASE("a ray hits the nearest solid collider, and says what it hit, where, and which way the surface faces")
{
    Fixture f;
    const EntityId near_ = f.add({0, 0, -5}, box({1, 1, 1}), "Near");
    f.add({0, 0, -10}, box({1, 1, 1}), "Far");

    RayHit hit;
    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == near_);
    CHECK(hit.distance == doctest::Approx(4.0f));
    CHECK(hit.point.z == doctest::Approx(-4.0f));
    CHECK(hit.normal.z == doctest::Approx(1.0f)); // facing back at the ray

    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 3.0f, ~0u, &hit));  // too short
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, 1}}, 100.0f, ~0u, &hit)); // the other way
    CHECK(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, nullptr));   // the answer alone
}

TEST_CASE("a direction that is not of length 1 is made so, and one that is nothing or not a number hits nothing")
{
    Fixture f;
    f.add({0, 0, -5}, box({1, 1, 1}));
    RayHit hit;
    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -10}}, 100.0f, ~0u, &hit));
    CHECK(hit.distance == doctest::Approx(4.0f));
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, 0}}, 100.0f, ~0u, &hit));
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {std::numeric_limits<float>::quiet_NaN(), 0, -1}}, 100.0f, ~0u, &hit));
    CHECK_FALSE(f.physics.raycast({{std::numeric_limits<float>::infinity(), 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, -1.0f, ~0u, &hit));
}

TEST_CASE("a ray goes through triggers, and only sees the groups of the mask")
{
    Fixture f;
    f.add({0, 0, -3}, box({1, 1, 1}, /*trigger*/ true), "Zone");
    const EntityId wall = f.add({0, 0, -8}, box({1, 1, 1}, false, /*layer*/ 4), "Wall");
    const EntityId other = f.add({0, 0, -12}, box({1, 1, 1}, false, /*layer*/ 2), "Other");

    RayHit hit;
    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == wall); // not the zone in front of it

    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, 2u, &hit));
    CHECK(hit.entity == other); // the group of the mask only
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, 8u, &hit));
    CHECK_FALSE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, 0u, &hit));
}

TEST_CASE("a ray that starts inside a collider hits it at distance 0")
{
    Fixture f;
    const EntityId room = f.add({0, 0, 0}, box({5, 5, 5}));
    RayHit hit;
    REQUIRE(f.physics.raycast({{0, 0, 0}, {1, 0, 0}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == room);
    CHECK(hit.distance == 0.0f);
}

TEST_CASE("every collider along a ray is found, nearest first, and the count is the whole count however little room there is")
{
    Fixture f;
    const EntityId third = f.add({0, 0, -9}, sphere(1.0f));
    const EntityId first = f.add({0, 0, -3}, sphere(1.0f));
    const EntityId second = f.add({0, 0, -6}, box({1, 1, 1}));
    f.add({5, 0, -6}, sphere(1.0f)); // not on the ray

    RayHit hits[3];
    CHECK(f.physics.raycastAll({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, hits, 3) == 3);
    CHECK(hits[0].entity == first);
    CHECK(hits[1].entity == second);
    CHECK(hits[2].entity == third);
    CHECK(hits[0].distance < hits[1].distance);
    CHECK(hits[1].distance < hits[2].distance);

    RayHit one[1];
    CHECK(f.physics.raycastAll({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, one, 1) == 3); // only the nearest is written, the number is 3
    CHECK(one[0].entity == first);
    CHECK(f.physics.raycastAll({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, nullptr, 0) == 3);
    CHECK(f.physics.raycastAll({{0, 0, 0}, {0, 0, -1}}, 7.0f, ~0u, hits, 3) == 2); // the third is too far
}

TEST_CASE("a collider goes where its entity goes: moved, scaled, and under a parent")
{
    Fixture f;
    const EntityId rig = f.world.scene.createEntity("Rig");
    f.world.scene.transform(rig).position = {0, 0, -10};
    f.world.scene.transform(rig).scale = {2, 2, 2};
    const EntityId child = f.world.scene.createEntity("Child");
    f.world.scene.setParent(child, rig, false);
    f.world.scene.transform(child).position = {0, 0, 1}; // 1 from the rig, which is 2 in the world: at z = -8
    f.world.scene.setCollider(child, box({0.5f, 0.5f, 0.5f})); // a unit cube, twice as big under the rig: its near face is at z = -7

    RayHit hit;
    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == child);
    CHECK(hit.distance == doctest::Approx(10.0f - 2.0f - 1.0f)); // 7 away

    f.world.scene.transform(rig).position = {0, 0, -20}; // moving the parent moves the collider
    REQUIRE(f.physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.distance == doctest::Approx(20.0f - 2.0f - 1.0f));
}

TEST_CASE("the offset of a collider moves its shape away from the entity")
{
    Fixture f;
    Collider collider = sphere(1.0f);
    collider.offset = {5.0f, 0.0f, 0.0f};
    const EntityId entity = f.add({0, 0, 0}, collider);
    RayHit hit;
    CHECK_FALSE(f.physics.raycast({{0, 0, -10}, {0, 0, 1}}, 100.0f, ~0u, &hit)); // nothing at the entity's own place
    REQUIRE(f.physics.raycast({{5, 0, -10}, {0, 0, 1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == entity);
}

// --- Sphere casts ---------------------------------------------------------------------------------------------------

TEST_CASE("a sphere cast says how far a sphere can go: the place it stops at is on the thing it hit")
{
    Fixture f;
    const EntityId wall = f.add({0, 0, -10}, box({5, 5, 0.5f}));
    RayHit hit;
    REQUIRE(f.physics.sphereCast({0, 0, 0}, 1.0f, {0, 0, -1}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == wall);
    CHECK(hit.distance == doctest::Approx(8.5f).epsilon(1e-3)); // the wall's face is at -9.5 and the sphere's radius is 1
    CHECK(hit.point.z == doctest::Approx(-9.5f).epsilon(1e-3));
    CHECK(hit.normal.z == doctest::Approx(1.0f).epsilon(1e-3));
}

TEST_CASE("a sphere gets through a gap that is wide enough, and a wider sphere does not")
{
    Fixture f;
    f.add({-1.5f, 0, -10}, box({1, 5, 1}), "Left");   // the gap between them is 1 wide: x from -0.5 to 0.5
    f.add({1.5f, 0, -10}, box({1, 5, 1}), "Right");
    RayHit hit;
    CHECK_FALSE(f.physics.sphereCast({0, 0, 0}, 0.4f, {0, 0, -1}, 100.0f, ~0u, &hit));
    CHECK(f.physics.sphereCast({0, 0, 0}, 0.6f, {0, 0, -1}, 100.0f, ~0u, &hit));
}

TEST_CASE("a sphere cast passes through triggers, respects the mask, and refuses what makes no sense")
{
    Fixture f;
    f.add({0, 0, -5}, box({1, 1, 1}, true), "Zone");
    RayHit hit;
    CHECK_FALSE(f.physics.sphereCast({0, 0, 0}, 0.5f, {0, 0, -1}, 100.0f, ~0u, &hit));
    f.add({0, 0, -10}, box({1, 1, 1}, false, 2), "Wall");
    CHECK_FALSE(f.physics.sphereCast({0, 0, 0}, 0.5f, {0, 0, -1}, 100.0f, 1u, &hit));
    CHECK(f.physics.sphereCast({0, 0, 0}, 0.5f, {0, 0, -1}, 100.0f, 2u, &hit));
    CHECK_FALSE(f.physics.sphereCast({0, 0, 0}, -1.0f, {0, 0, -1}, 100.0f, ~0u, &hit));
    CHECK_FALSE(f.physics.sphereCast({0, 0, 0}, 0.5f, {0, 0, 0}, 100.0f, ~0u, &hit));
}

// --- Overlaps -------------------------------------------------------------------------------------------------------

TEST_CASE("an overlap test finds the colliders that touch the shape, solid or trigger, and only the groups of the mask")
{
    Fixture f;
    const EntityId solid = f.add({1, 0, 0}, box({0.5f, 0.5f, 0.5f}), "Solid");
    const EntityId zone = f.add({0, 1, 0}, sphere(0.5f, true), "Zone");
    f.add({10, 0, 0}, sphere(0.5f), "Far");
    const EntityId other = f.add({0, 0, 1}, sphere(0.5f, false, 2), "Other");

    EntityId found[8];
    size_t count = f.physics.overlapSphere({0, 0, 0}, 1.0f, ~0u, found, 8);
    REQUIRE(count == 3);
    const std::vector<EntityId> all(found, found + count);
    CHECK(std::find(all.begin(), all.end(), solid) != all.end());
    CHECK(std::find(all.begin(), all.end(), zone) != all.end());
    CHECK(std::find(all.begin(), all.end(), other) != all.end());

    count = f.physics.overlapSphere({0, 0, 0}, 1.0f, 2u, found, 8);
    REQUIRE(count == 1);
    CHECK(found[0] == other);
    CHECK(f.physics.overlapSphere({0, 0, 0}, 1.0f, 0u, found, 8) == 0);
}

TEST_CASE("touching counts, and the count is the whole count however little room there is")
{
    Fixture f;
    f.add({2, 0, 0}, sphere(1.0f)); // touches a sphere of 1 at the origin
    f.add({-2, 0, 0}, sphere(1.0f));
    f.add({0, 2.5f, 0}, sphere(1.0f));
    EntityId found[1];
    CHECK(f.physics.overlapSphere({0, 0, 0}, 1.0f, ~0u, found, 1) == 2); // the two that touch; one is written
    CHECK(f.physics.overlapSphere({0, 0, 0}, 1.0f, ~0u, nullptr, 0) == 2);
    CHECK(f.physics.overlapSphere({0, 0, 0}, 0.5f, ~0u, found, 1) == 0);
}

TEST_CASE("boxes and capsules find what they touch, a box turned and scaled the way its transform says")
{
    Fixture f;
    const EntityId target = f.add({4, 0, 0}, sphere(0.5f));
    EntityId found[4];

    Transform place;
    place.position = {0, 0, 0};
    CHECK(f.physics.overlapBox(place, {3, 1, 1}, ~0u, found, 4) == 0);
    place.scale = {2, 1, 1}; // twice as long: 6 half, reaches 5.5 .. the sphere at 3.5 .. 4.5
    REQUIRE(f.physics.overlapBox(place, {3, 1, 1}, ~0u, found, 4) == 1);
    CHECK(found[0] == target);

    place.rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY()); // turned to lie along z: no longer reaches
    CHECK(f.physics.overlapBox(place, {3, 1, 1}, ~0u, found, 4) == 0);

    CHECK(f.physics.overlapCapsule({0, 0, 0}, {3.6f, 0, 0}, 0.2f, ~0u, found, 4) == 1);
    CHECK(f.physics.overlapCapsule({0, 0, 0}, {2.0f, 0, 0}, 0.2f, ~0u, found, 4) == 0);
}

TEST_CASE("an overlap test with numbers that make no sense finds nothing")
{
    Fixture f;
    f.add({0, 0, 0}, sphere(1.0f));
    EntityId found[1];
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(f.physics.overlapSphere({nan, 0, 0}, 1.0f, ~0u, found, 1) == 0);
    CHECK(f.physics.overlapSphere({0, 0, 0}, -1.0f, ~0u, found, 1) == 0);
    CHECK(f.physics.overlapCapsule({0, 0, 0}, {nan, 0, 0}, 1.0f, ~0u, found, 1) == 0);
    Transform place;
    place.position = {nan, 0, 0};
    CHECK(f.physics.overlapBox(place, {1, 1, 1}, ~0u, found, 1) == 0);
}

TEST_CASE("two entities overlap when their colliders touch, whatever their groups say, and not when one has none or is gone")
{
    Fixture f;
    const EntityId a = f.add({0, 0, 0}, sphere(1.0f, false, 1, 1));
    const EntityId b = f.add({1.5f, 0, 0}, sphere(1.0f, false, 2, 2)); // groups that do not look at each other
    const EntityId c = f.add({10, 0, 0}, sphere(1.0f));
    const EntityId bare = f.world.scene.createEntity("Bare");

    CHECK(f.physics.overlaps(a, b));
    CHECK(f.physics.overlaps(b, a));
    CHECK_FALSE(f.physics.overlaps(a, c));
    CHECK_FALSE(f.physics.overlaps(a, bare));
    CHECK_FALSE(f.physics.overlaps(a, EntityId{9999}));
    f.world.scene.destroy(b);
    CHECK_FALSE(f.physics.overlaps(a, b));
}

// --- The screen -----------------------------------------------------------------------------------------------------

TEST_CASE("the ray through the middle of the screen goes where the camera looks, and the sides lean to the sides")
{
    Fixture f;
    f.canvas.setScreen({200.0f, 100.0f}, 1.0f);
    const EntityId camera = f.world.scene.createEntity("Camera");
    f.world.scene.transform(camera).position = {0, 2, 5};
    f.world.scene.setCamera(camera, CameraSettings{Angle::degrees(90.0f), 0.1f, 100.0f});
    f.world.scene.setActiveCamera(camera);

    Ray ray;
    REQUIRE(f.physics.screenRay({100.0f, 50.0f}, &ray)); // the middle
    CHECK(ray.origin.y == doctest::Approx(2.0f));
    CHECK(ray.direction.z == doctest::Approx(-1.0f));
    CHECK(ray.direction.x == doctest::Approx(0.0f).scale(1.0));

    REQUIRE(f.physics.screenRay({200.0f, 50.0f}, &ray)); // the right edge: the half angle sideways is 45 degrees, times the aspect ratio of 2
    CHECK(ray.direction.x > 0.0f);
    CHECK(ray.direction.x == doctest::Approx(2.0f / std::sqrt(5.0f)).epsilon(1e-4));
    CHECK(ray.direction.y == doctest::Approx(0.0f).scale(1.0));

    REQUIRE(f.physics.screenRay({100.0f, 0.0f}, &ray)); // the top: up
    CHECK(ray.direction.y > 0.0f);
    CHECK(ray.direction.y == doctest::Approx(1.0f / std::sqrt(2.0f)).epsilon(1e-4));
    CHECK(length(ray.direction) == doctest::Approx(1.0f));
}

TEST_CASE("a screen ray follows the camera when it is turned, and picks what it points at")
{
    Fixture f;
    f.canvas.setScreen({100.0f, 100.0f}, 1.0f);
    const EntityId camera = f.world.scene.createEntity("Camera");
    f.world.scene.transform(camera).rotation = Quat::angleAxis(Angle::degrees(-90.0f), Vec3::unitY()); // looks along +x
    f.world.scene.setCamera(camera, CameraSettings{});
    f.world.scene.setActiveCamera(camera);
    const EntityId target = f.add({10, 0, 0}, sphere(1.0f));

    Ray ray;
    REQUIRE(f.physics.screenRay({50.0f, 50.0f}, &ray));
    CHECK(ray.direction.x == doctest::Approx(1.0f));
    RayHit hit;
    REQUIRE(f.physics.raycast(ray, 100.0f, ~0u, &hit));
    CHECK(hit.entity == target);
}

TEST_CASE("there is no screen ray without an active camera, a ray to write, or a screen")
{
    Fixture f;
    Ray ray;
    CHECK_FALSE(f.physics.screenRay({0, 0}, &ray)); // no camera
    const EntityId camera = f.world.scene.createEntity("Camera");
    f.world.scene.setCamera(camera, CameraSettings{});
    f.world.scene.setActiveCamera(camera);
    CHECK(f.physics.screenRay({0, 0}, &ray));
    CHECK_FALSE(f.physics.screenRay({0, 0}, nullptr));
    f.canvas.setScreen({0.0f, 0.0f}, 1.0f);
    CHECK_FALSE(f.physics.screenRay({0, 0}, &ray));
}

// --- Moving a character ---------------------------------------------------------------------------------------------

TEST_CASE("a character moved with nothing in the way goes all the way")
{
    Fixture f;
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    MoveResult result;
    REQUIRE(f.physics.move(hero, {3, 0, 1}, &result));
    CHECK_FALSE(result.collided);
    CHECK_FALSE(result.grounded);
    CHECK(result.contacts == 0);
    CHECK(result.moved.x == doctest::Approx(3.0f));
    CHECK(result.position.z == doctest::Approx(1.0f));
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(3.0f));
    CHECK(f.physics.move(hero, {0, 0, 0}, nullptr)); // no motion, and no result wanted: fine
}

TEST_CASE("a character that walks into a wall stops with its edge at the wall, and says what it hit")
{
    Fixture f;
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    const EntityId wall = f.add({4, 0, 0}, box({0.5f, 3, 3}), "Wall"); // its face is at x = 3.5
    MoveResult result;
    REQUIRE(f.physics.move(hero, {10, 0, 0}, &result));
    CHECK(result.collided);
    CHECK(result.entity == wall);
    CHECK(result.normal.x == doctest::Approx(-1.0f).epsilon(1e-3));
    CHECK_FALSE(result.grounded);
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(3.0f).epsilon(0.002)); // 3.5 less the radius, and the little the skin leaves
    CHECK(f.world.scene.transform(hero).position.x <= 3.0f); // never into the wall
}

TEST_CASE("a character pushed diagonally at a wall slides along it")
{
    Fixture f;
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    f.add({4, 0, 0}, box({0.5f, 3, 30}), "Wall");
    MoveResult result;
    REQUIRE(f.physics.move(hero, {10, 0, 10}, &result));
    CHECK(result.collided);
    const Vec3 at = f.world.scene.transform(hero).position;
    CHECK(at.x == doctest::Approx(3.0f).epsilon(0.002)); // stopped by the wall...
    CHECK(at.z > 9.0f);                                   // ...and went on along it
}

TEST_CASE("a character that falls on a floor stands on it and is grounded, and a ceiling is not ground")
{
    Fixture f;
    const EntityId hero = f.add({0, 3, 0}, sphere(0.5f), "Hero");
    f.add({0, -1, 0}, box({20, 1, 20}), "Floor"); // its top is at y = 0
    f.add({0, 10, 0}, box({20, 1, 20}), "Ceiling");
    MoveResult result;
    REQUIRE(f.physics.move(hero, {0, -10, 0}, &result));
    CHECK(result.grounded);
    CHECK(result.normal.y == doctest::Approx(1.0f).epsilon(1e-3));
    CHECK(f.world.scene.transform(hero).position.y == doctest::Approx(0.5f).epsilon(0.005));

    REQUIRE(f.physics.move(hero, {0, 20, 0}, &result)); // up into the ceiling
    CHECK(result.collided);
    CHECK_FALSE(result.grounded);
    CHECK(result.normal.y < 0.0f);
}

TEST_CASE("a corner is met in two steps and the character ends up in it, not through it")
{
    Fixture f;
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    f.add({3, 0, 0}, box({0.5f, 3, 30}), "East");   // face at x = 2.5
    f.add({0, 0, 3}, box({30, 3, 0.5f}), "South");  // face at z = 2.5
    MoveResult result;
    REQUIRE(f.physics.move(hero, {10, 0, 10}, &result));
    const Vec3 at = f.world.scene.transform(hero).position;
    CHECK(at.x == doctest::Approx(2.0f).epsilon(0.005));
    CHECK(at.z == doctest::Approx(2.0f).epsilon(0.005));
    CHECK(result.contacts >= 2);
}

TEST_CASE("a character does not stop for triggers, for groups its collider does not look at, or for its own colliders and those below it")
{
    Fixture f;
    Collider mine = sphere(0.5f);
    mine.mask = 2; // looks at group 2 only
    const EntityId hero = f.add({0, 0, 0}, mine, "Hero");
    f.add({2, 0, 0}, box({0.5f, 3, 3}, /*trigger*/ true), "Zone");
    f.add({4, 0, 0}, box({0.5f, 3, 3}, false, /*layer*/ 1), "Wrong group");
    const EntityId hat = f.world.scene.createEntity("Hat"); // a solid collider on a child: part of the character
    f.world.scene.setParent(hat, hero, false);
    f.world.scene.setCollider(hat, box({0.2f, 0.2f, 0.2f}, false, 2));
    const EntityId stopper = f.add({8, 0, 0}, box({0.5f, 3, 3}, false, 2), "Stopper");

    MoveResult result;
    REQUIRE(f.physics.move(hero, {20, 0, 0}, &result));
    CHECK(result.entity == stopper);
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(7.0f).epsilon(0.002)); // 7.5 less the radius
}

TEST_CASE("a character that is put inside something is pushed out of it")
{
    Fixture f;
    f.add({0, 0, 0}, box({2, 2, 2}), "Block");
    const EntityId hero = f.add({1.8f, 0, 0}, sphere(0.5f), "Hero"); // inside the block's side
    MoveResult result;
    REQUIRE(f.physics.move(hero, {0, 0, 0}, &result));
    CHECK(result.collided);
    CHECK(f.world.scene.transform(hero).position.x >= 2.5f);
    CHECK(f.world.scene.transform(hero).position.x < 2.6f);
}

TEST_CASE("a capsule is a character too: it hits a wall with its side and stands on a floor with its end")
{
    Fixture f;
    const EntityId hero = f.add({0, 1.0f, 0}, capsule(0.4f, 0.5f), "Hero"); // 1.8 tall in all, its end is at y = 0.1
    f.add({4, 0, 0}, box({0.5f, 3, 3}), "Wall");
    f.add({0, -1, 0}, box({20, 1, 20}), "Floor"); // its top is at y = 0
    MoveResult result;
    REQUIRE(f.physics.move(hero, {10, 0, 0}, &result));
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(3.1f).epsilon(0.005)); // 3.5 less the radius
    REQUIRE(f.physics.move(hero, {0, -5, 0}, &result));
    CHECK(result.grounded);
    CHECK(f.world.scene.transform(hero).position.y == doctest::Approx(0.9f).epsilon(0.005)); // the lower end of the middle line at 0.5 below, and the radius of 0.4 under that
}

TEST_CASE("a character under a parent is moved in the world, so its own numbers change in the parent's space")
{
    Fixture f;
    const EntityId rig = f.world.scene.createEntity("Rig");
    f.world.scene.transform(rig).position = {100, 0, 0};
    f.world.scene.transform(rig).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY()); // the rig's z is the world's x
    const EntityId hero = f.world.scene.createEntity("Hero");
    f.world.scene.setParent(hero, rig, false);
    f.world.scene.setCollider(hero, sphere(0.5f));

    MoveResult result;
    REQUIRE(f.physics.move(hero, {2, 0, 0}, &result)); // two along the world's x
    CHECK(result.position.x == doctest::Approx(102.0f));
    CHECK(f.world.scene.worldMatrix(hero)[3].x == doctest::Approx(102.0f));
    CHECK(f.world.scene.transform(hero).position.z == doctest::Approx(2.0f)); // in the rig's own space that is along z
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(0.0f).scale(1.0));
}

TEST_CASE("only an entity with a sphere or a capsule can be moved, and the reason is told")
{
    Fixture f;
    const EntityId crate = f.add({0, 0, 0}, box({1, 1, 1}), "Crate");
    const EntityId bare = f.world.scene.createEntity("Bare");
    setLastError("");
    CHECK_FALSE(f.physics.move(crate, {1, 0, 0}, nullptr));
    CHECK(std::string(lastError()).find("sphere or a capsule") != std::string::npos);
    setLastError("");
    CHECK_FALSE(f.physics.move(bare, {1, 0, 0}, nullptr));
    CHECK_FALSE(std::string(lastError()).empty());
    setLastError("");
    CHECK_FALSE(f.physics.move(EntityId{9999}, {1, 0, 0}, nullptr));
    CHECK(std::string(lastError()).find("does not exist") != std::string::npos);
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    CHECK_FALSE(f.physics.move(hero, {std::numeric_limits<float>::quiet_NaN(), 0, 0}, nullptr));
    CHECK(f.world.scene.transform(hero).position.x == 0.0f); // not moved by a number that is not one
}

// --- Events ---------------------------------------------------------------------------------------------------------

TEST_CASE("an entity is told when something enters its trigger, while it stays, and when it leaves")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId player = f.add({0, 0, 0}, sphere(0.5f), "Player");
    f.world.scene.attach<Recorder>(player, &log, "player");
    const EntityId coin = f.add({5, 0, 0}, sphere(0.5f, /*trigger*/ true), "Coin"); // no object: scenery that is a zone

    f.physics.updateEvents();
    CHECK(log.empty()); // apart

    f.world.scene.transform(coin).position = {0.5f, 0, 0};
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"player triggerEnter " + std::to_string(coin.id)});
    log.clear();
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"player triggerStay " + std::to_string(coin.id)});
    log.clear();

    f.world.scene.transform(coin).position = {5, 0, 0};
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"player triggerExit " + std::to_string(coin.id)});
    log.clear();
    f.physics.updateEvents();
    CHECK(log.empty());
}

TEST_CASE("both entities are told, each about the other, and solid colliders report collisions, not triggers")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId a = f.add({0, 0, 0}, sphere(1.0f), "A");
    const EntityId b = f.add({1, 0, 0}, sphere(1.0f), "B");
    f.world.scene.attach<Recorder>(a, &log, "a");
    f.world.scene.attach<Recorder>(b, &log, "b");

    f.physics.updateEvents();
    REQUIRE(log.size() == 2);
    CHECK(std::find(log.begin(), log.end(), "a collisionEnter " + std::to_string(b.id)) != log.end());
    CHECK(std::find(log.begin(), log.end(), "b collisionEnter " + std::to_string(a.id)) != log.end());
    log.clear();
    f.physics.updateEvents();
    CHECK(log.size() == 2);
    CHECK(log[0].find("collisionStay") != std::string::npos);
}

TEST_CASE("pairs where neither entity has an object are not looked at, and nor are colliders that do not look at each other's group")
{
    Fixture f;
    std::vector<std::string> log;
    f.add({0, 0, 0}, sphere(1.0f), "Scenery 1");
    f.add({0, 0, 0}, sphere(1.0f), "Scenery 2");
    const EntityId watcher = f.add({0, 0, 0}, sphere(1.0f, false, /*layer*/ 4, /*mask*/ 4), "Watcher"); // looks at group 4 only
    f.world.scene.attach<Recorder>(watcher, &log, "watcher");
    f.physics.updateEvents();
    CHECK(log.empty()); // the scenery is in group 1 and the watcher only looks at group 4; and neither piece of scenery has an object

    const EntityId friend_ = f.add({0, 0, 0}, sphere(1.0f, false, 4, 4), "Friend");
    f.physics.updateEvents();
    CHECK(log.size() == 1);
    CHECK(log[0] == "watcher collisionEnter " + std::to_string(friend_.id));
}

TEST_CASE("an entity with an object among a crowd of colliders without one is told about the few it touches, in the order of the pairs")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId listener = f.add({0, 0, 0}, sphere(1.0f), "Listener"); // the first made: the smallest id
    f.world.scene.attach<Recorder>(listener, &log, "listener");
    std::vector<EntityId> near, far;
    for (int i = 0; i < 300; ++i) { // a crowd that is all in one place, far from the listener, and overlaps itself everywhere (and nobody is told)
        far.push_back(f.add({100.0f, 0, 0}, sphere(1.0f), "Far"));
    }
    for (int i = 0; i < 3; ++i) near.push_back(f.add({0.5f, 0, 0}, sphere(1.0f), "Near"));

    f.physics.updateEvents();
    std::vector<std::string> expected;
    for (const EntityId entity : near) expected.push_back("listener collisionEnter " + std::to_string(entity.id));
    CHECK(log == expected); // only the three it touches, in the order of the pairs (the others have larger ids, in the order they were made)
    log.clear();

    f.physics.updateEvents();
    CHECK(log.size() == 3);
    for (const std::string& line : log) CHECK(line.find("collisionStay") != std::string::npos);
}

TEST_CASE("entities that all have objects and all touch are each told once about each of the others, however far apart in the list they are")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId a = f.add({0, 0, 0}, sphere(1.0f), "A");
    for (int i = 0; i < 5; ++i) f.add({50.0f + static_cast<float>(i) * 10.0f, 0, 0}, sphere(1.0f), "In between"); // other colliders between them in the list
    const EntityId b = f.add({0.5f, 0, 0}, sphere(1.0f), "B");
    for (int i = 0; i < 5; ++i) f.add({-50.0f - static_cast<float>(i) * 10.0f, 0, 0}, sphere(1.0f), "In between");
    const EntityId c = f.add({0, 0.5f, 0}, sphere(1.0f), "C");
    f.world.scene.attach<Recorder>(a, &log, "a");
    f.world.scene.attach<Recorder>(b, &log, "b");
    f.world.scene.attach<Recorder>(c, &log, "c");

    f.physics.updateEvents();
    REQUIRE(log.size() == 6); // three pairs, two events each: not four, not twelve
    const auto told = [&](const char* who, EntityId other) { return std::count(log.begin(), log.end(), std::string(who) + " collisionEnter " + std::to_string(other.id)); };
    CHECK(told("a", b) == 1);
    CHECK(told("a", c) == 1);
    CHECK(told("b", a) == 1);
    CHECK(told("b", c) == 1);
    CHECK(told("c", a) == 1);
    CHECK(told("c", b) == 1);
}

TEST_CASE("a pair that stops touching is told once with an exit, and its trigger flag is the one it touched with")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId player = f.add({0, 0, 0}, sphere(0.5f), "Player");
    f.world.scene.attach<Recorder>(player, &log, "player");
    const EntityId zone = f.add({0, 0, 0}, sphere(1.0f, /*trigger*/ true), "Zone");
    f.physics.updateEvents();
    log.clear();
    f.world.scene.transform(zone).position = {10, 0, 0};
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"player triggerExit " + std::to_string(zone.id)}); // a trigger exit, not a collision exit
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("once its lists have their room, updating the events allocates nothing, with a crowd of colliders and with things touching")
{
    Fixture f;
    int events = 0;
    const EntityId listener = f.add({0, 0, 0}, sphere(1.0f), "Listener");
    f.world.scene.attach<Tally>(listener, &events);
    for (int i = 0; i < 200; ++i) f.add({100.0f + static_cast<float>(i), 0, 0}, sphere(1.0f), "Crowd");
    for (int i = 0; i < 4; ++i) f.add({0.5f, 0, 0}, sphere(1.0f), "Near");

    f.physics.updateEvents(); // the lists grow to what the scene needs
    f.physics.updateEvents();
    const int eventsBefore = events;
    const AllocationTotals before = allocationTotals();
    f.physics.updateEvents();
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
    CHECK(events - eventsBefore == 4); // and it did tell the listener about the four things it touches
}
#endif

TEST_CASE("an entity that is destroyed while it touches is gone from the other's point of view with an exit")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId player = f.add({0, 0, 0}, sphere(0.5f), "Player");
    f.world.scene.attach<Recorder>(player, &log, "player");
    const EntityId coin = f.add({0.2f, 0, 0}, sphere(0.5f, true), "Coin");
    f.physics.updateEvents();
    log.clear();

    f.world.scene.destroy(coin);
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"player triggerExit " + std::to_string(coin.id)});
    CHECK_FALSE(f.world.scene.exists(coin));
}

TEST_CASE("a hook may destroy entities: the destruction happens after the events, and nothing is told twice")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId a = f.add({0, 0, 0}, sphere(1.0f), "A");
    const EntityId b = f.add({0.5f, 0, 0}, sphere(1.0f), "B");
    Recorder& first = f.world.scene.attach<Recorder>(a, &log, "a");
    f.world.scene.attach<Recorder>(b, &log, "b");
    first.destroyOnTouch = true;

    f.physics.updateEvents();
    CHECK_FALSE(f.world.scene.exists(a));
    CHECK(f.world.scene.exists(b));
    CHECK(std::count(log.begin(), log.end(), "a collisionEnter " + std::to_string(b.id)) == 1);
}

TEST_CASE("the collider of an entity that is moved by a parent touches things as it is moved")
{
    Fixture f;
    std::vector<std::string> log;
    const EntityId rig = f.world.scene.createEntity("Rig");
    const EntityId hand = f.world.scene.createEntity("Hand");
    f.world.scene.setParent(hand, rig, false);
    f.world.scene.setCollider(hand, sphere(0.5f, true));
    f.world.scene.attach<Recorder>(hand, &log, "hand");
    const EntityId button = f.add({10, 0, 0}, sphere(0.5f), "Button");

    f.physics.updateEvents();
    CHECK(log.empty());
    f.world.scene.transform(rig).position = {10, 0, 0}; // the parent walks the hand to the button
    f.physics.updateEvents();
    CHECK(log == std::vector<std::string>{"hand triggerEnter " + std::to_string(button.id)});
}

// --- Rigid bodies ---------------------------------------------------------------------------------------------------

TEST_CASE("a character is not stopped by a dynamic body, which the simulation pushes out of its way, but is by a static one")
{
    Fixture f;
    const EntityId hero = f.add({0, 0, 0}, sphere(0.5f), "Hero");
    const EntityId crate = f.add({3, 0, 0}, box({0.5f, 0.5f, 0.5f}), "Crate");
    f.world.scene.setRigidBody(crate, RigidBody{}); // dynamic
    MoveResult result;
    REQUIRE(f.physics.move(hero, {6, 0, 0}, &result));
    CHECK_FALSE(result.collided);
    CHECK(f.world.scene.transform(hero).position.x == doctest::Approx(6.0f));

    const EntityId wall = f.add({10, 0, 0}, box({0.5f, 3, 3}), "Wall");
    RigidBody still;
    still.type = BodyType::Static;
    f.world.scene.setRigidBody(wall, still);
    REQUIRE(f.physics.move(hero, {10, 0, 0}, &result));
    CHECK(result.collided);
    CHECK(result.entity == wall);
}

TEST_CASE("gravity and pushes go through the physics to the simulation, and the reason is told for what cannot be pushed")
{
    Fixture f;
    CHECK(f.physics.gravity().y == doctest::Approx(-9.81f));
    f.physics.setGravity({0, -3, 0});
    CHECK(f.physics.gravity().y == doctest::Approx(-3.0f));
    f.physics.setGravity({std::numeric_limits<float>::quiet_NaN(), 0, 0}); // not a number: ignored
    CHECK(f.physics.gravity().y == doctest::Approx(-3.0f));

    const EntityId ball = f.add({0, 5, 0}, sphere(0.5f), "Ball");
    RigidBody body;
    body.gravityScale = 0.0f;
    f.world.scene.setRigidBody(ball, body);
    CHECK(f.physics.setVelocity(ball, {1, 2, 3}));
    CHECK(f.physics.velocity(ball) == Vec3{1.0f, 2.0f, 3.0f});
    CHECK(f.physics.addForce(ball, {1, 0, 0}));
    CHECK(f.physics.addImpulse(ball, {0, 1, 0}));
    CHECK(f.physics.addTorque(ball, {0, 0, 1}));
    CHECK(f.physics.setAngularVelocity(ball, {0, 4, 0}));
    CHECK(f.physics.angularVelocity(ball).y == doctest::Approx(4.0f));
    CHECK_FALSE(f.physics.isSleeping(ball));

    const EntityId wall = f.add({0, 0, 0}, box({0.5f, 0.5f, 0.5f}), "Wall");
    setLastError("");
    CHECK_FALSE(f.physics.addForce(wall, {1, 0, 0})); // a collider, but no body
    CHECK(std::string(lastError()).find("not a dynamic rigid body") != std::string::npos);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    setLastError("");
    CHECK_FALSE(f.physics.addImpulse(ball, {nan, 0, 0}));
    CHECK(std::string(lastError()).find("not a number") != std::string::npos);
    CHECK_FALSE(f.physics.setVelocity(ball, {nan, 0, 0}));
    CHECK(f.physics.velocity(wall) == Vec3{});
}

TEST_CASE("a query only looks at the layers it asks for, and gives the same answer as when every layer is looked at")
{
    Fixture f;
    std::vector<EntityId> crowd;
    for (int i = 0; i < 50; ++i) crowd.push_back(f.add({static_cast<float>(i) * 3.0f, 0, 0}, sphere(1.0f, false, i % 2 == 0 ? 1u : 2u), "Crowd"));
    EntityId all[64];
    EntityId first[64];
    EntityId second[64];
    const size_t everything = f.physics.overlapSphere({0, 0, 0}, 1000.0f, 0xFFFFFFFFu, all, 64);
    const size_t inFirst = f.physics.overlapSphere({0, 0, 0}, 1000.0f, 1u, first, 64);
    const size_t inSecond = f.physics.overlapSphere({0, 0, 0}, 1000.0f, 2u, second, 64);
    CHECK(everything == 50);
    CHECK(inFirst == 25);
    CHECK(inSecond == 25);
    CHECK(f.physics.overlapSphere({0, 0, 0}, 1000.0f, 4u, nullptr, 0) == 0); // a layer nothing is in

    RayHit hit;
    CHECK(f.physics.raycast({{-5, 0, 0}, {1, 0, 0}}, 100.0f, 2u, &hit)); // the first thing in layer 2 is the second one, not the first one that the ray meets
    CHECK(hit.entity == crowd[1]); // at x = 3; the sphere at x = 0 is in layer 1
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("a query allocates nothing for the colliders it looks at")
{
    Fixture f;
    for (int i = 0; i < 500; ++i) f.add({static_cast<float>(i) * 3.0f, 0, 0}, sphere(1.0f), "Crowd");
    EntityId out[8];
    static_cast<void>(f.physics.overlapSphere({0, 0, 0}, 4.0f, 0xFFFFFFFFu, out, 8)); // the first call may make what the scene's registry needs
    const AllocationTotals before = allocationTotals();
    const size_t count = f.physics.overlapSphere({0, 0, 0}, 4.0f, 0xFFFFFFFFu, out, 8);
    const AllocationTotals after = allocationTotals();
    CHECK(count == 2);
    CHECK(after.allocations == before.allocations);
}
#endif
