// Tests of PhysicsDebug: the colliders drawn as lines.
#include <doctest/doctest.h>

#include "fixtures/NullWorld.hpp"
#include "engine/physics/PhysicsDebug.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    EntityId add(World& world, const Collider& collider, const Vec3& at = {})
    {
        const EntityId entity = world.scene.createEntity("Thing");
        world.scene.transform(entity).position = at;
        world.scene.setCollider(entity, collider);
        return entity;
    }

    constexpr size_t sphereVertices = 3 * 2 * DebugDrawImpl::circleSegments; // three circles, a line for each segment, two vertices for each line

} // namespace

TEST_CASE("a scene without colliders draws nothing")
{
    World world;
    DebugDrawImpl debug;
    debug.setEnabled(true);
    drawColliders(world.scene, debug);
    CHECK(debug.vertices().empty());
}

TEST_CASE("a sphere is three circles, a box is its twelve edges, and a capsule is two spheres and four lines")
{
    World world;
    DebugDrawImpl debug;
    debug.setEnabled(true);

    Collider sphere;
    sphere.shape = ColliderShape::Sphere;
    sphere.size = {1.0f, 0.0f, 0.0f};
    add(world, sphere);
    drawColliders(world.scene, debug);
    CHECK(debug.vertices().size() == sphereVertices);

    debug.clear();
    World boxWorld;
    add(boxWorld, Collider{});
    drawColliders(boxWorld.scene, debug);
    CHECK(debug.vertices().size() == 24);

    debug.clear();
    World capsuleWorld;
    Collider capsule;
    capsule.shape = ColliderShape::Capsule;
    capsule.size = {0.5f, 1.0f, 0.0f};
    add(capsuleWorld, capsule);
    drawColliders(capsuleWorld.scene, debug);
    CHECK(debug.vertices().size() == 2 * sphereVertices + 4 * 2);
}

TEST_CASE("solid colliders are green and triggers are yellow, and they are drawn where the entity is")
{
    World world;
    DebugDrawImpl debug;
    debug.setEnabled(true);
    Collider solid;
    solid.shape = ColliderShape::Sphere;
    solid.size = {1.0f, 0.0f, 0.0f};
    add(world, solid, {10, 0, 0});
    drawColliders(world.scene, debug);
    REQUIRE(!debug.vertices().empty());
    const DebugVertex green = debug.vertices().front();
    CHECK(green.g > green.r);
    CHECK(green.x >= 9.0f); // around x = 10
    CHECK(green.x <= 11.0f);

    debug.clear();
    World zones;
    Collider zone = solid;
    zone.trigger = true;
    add(zones, zone);
    drawColliders(zones.scene, debug);
    REQUIRE(!debug.vertices().empty());
    const DebugVertex yellow = debug.vertices().front();
    CHECK(yellow.r > 200);
    CHECK(yellow.g > 150);
    CHECK(yellow.b < 100);
}

TEST_CASE("a collider under a parent is drawn at the place the parent gives it")
{
    World world;
    DebugDrawImpl debug;
    debug.setEnabled(true);
    const EntityId rig = world.scene.createEntity("Rig");
    world.scene.transform(rig).position = {0, 50, 0};
    const EntityId child = world.scene.createEntity("Child");
    world.scene.setParent(child, rig, false);
    Collider sphere;
    sphere.shape = ColliderShape::Sphere;
    sphere.size = {1.0f, 0.0f, 0.0f};
    world.scene.setCollider(child, sphere);
    drawColliders(world.scene, debug);
    REQUIRE(!debug.vertices().empty());
    CHECK(debug.vertices().front().y > 48.0f);
    CHECK(debug.vertices().front().y < 52.0f);
}
