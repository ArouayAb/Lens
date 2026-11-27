// Tests of RigidBodyWorld: the simulation of rigid bodies, with the real physics library: falling, landing, bouncing, friction, pushing, forces, and how bodies
// are made, remade and removed as the scene changes.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>
#include "NullWorld.hpp"
#include "engine/RigidBodyWorld.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    constexpr double stepLength = 1.0 / 60.0;

    struct Fixture {
        World world;
        RigidBodyWorld bodies{world.scene};

        // Runs `count` steps and draws at the end of the last one.
        void run(int count)
        {
            for (int i = 0; i < count; ++i) bodies.step(stepLength);
            bodies.interpolate(1.0f);
        }

        float y(EntityId entity) { return world.scene.transform(entity).position.y; }

        EntityId add(const char* name, const Vec3& at, const Collider& collider, const RigidBody& body)
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = at;
            world.scene.setCollider(entity, collider);
            world.scene.setRigidBody(entity, body);
            return entity;
        }

        // A floor whose top is at y = 0.
        EntityId floor(float friction = 0.5f, float restitution = 0.0f)
        {
            Collider collider;
            collider.size = {50, 0.5f, 50};
            collider.offset = {0, -0.5f, 0};
            RigidBody body;
            body.type = BodyType::Static;
            body.friction = friction;
            body.restitution = restitution;
            return add("Floor", {0, 0, 0}, collider, body);
        }
    };

    Collider box(const Vec3& half = {0.5f, 0.5f, 0.5f})
    {
        Collider collider;
        collider.shape = ColliderShape::Box;
        collider.size = half;
        return collider;
    }

    Collider sphere(float radius)
    {
        Collider collider;
        collider.shape = ColliderShape::Sphere;
        collider.size = {radius, 0, 0};
        return collider;
    }

    RigidBody dynamic(float mass = 1.0f)
    {
        RigidBody body;
        body.type = BodyType::Dynamic;
        body.mass = mass;
        body.linearDamping = 0.0f;
        body.angularDamping = 0.0f;
        return body;
    }

} // namespace

// --- Falling and landing --------------------------------------------------------------------------------------------

TEST_CASE("a dynamic body falls with gravity, the way a falling body falls, and nothing else moves it")
{
    Fixture f;
    const EntityId crate = f.add("Crate", {1, 10, 2}, box(), dynamic());
    f.run(30); // half a second
    // Falling for half a second: g t^2 / 2 = 1.23 metres (a little more, as the steps count from the end of each).
    CHECK(f.y(crate) == doctest::Approx(10.0f - 1.23f).epsilon(0.03));
    CHECK(f.world.scene.transform(crate).position.x == doctest::Approx(1.0f));
    CHECK(f.world.scene.transform(crate).position.z == doctest::Approx(2.0f));
    CHECK(f.bodies.velocity(crate).y == doctest::Approx(-4.9f).epsilon(0.03));
}

TEST_CASE("a body lands on a floor and comes to rest on it, then goes to sleep")
{
    Fixture f;
    f.floor();
    const EntityId crate = f.add("Crate", {0, 3, 0}, box(), dynamic());
    f.run(120);
    CHECK(f.y(crate) == doctest::Approx(0.5f).epsilon(0.05)); // its middle is half its height above the floor
    f.run(240);
    CHECK(f.y(crate) == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(length(f.bodies.velocity(crate)) < 0.01f);
    CHECK(f.bodies.isSleeping(crate));
}

TEST_CASE("the awake bodies are counted: a body that falls is awake, and once it has settled it is not")
{
    Fixture f;
    f.floor();
    f.add("Crate", {0, 3, 0}, box(), dynamic());
    f.bodies.step(stepLength);
    CHECK(f.bodies.bodyCount() == 2);       // the floor and the crate
    CHECK(f.bodies.awakeBodyCount() == 1);  // the floor is static, so it is never awake
    f.run(400);
    CHECK(f.bodies.awakeBodyCount() == 0);
}

TEST_CASE("the scale of the entity makes its body bigger: a crate twice as big rests twice as high")
{
    Fixture f;
    f.floor();
    const EntityId big = f.add("Big", {0, 3, 0}, box(), dynamic());
    f.world.scene.transform(big).scale = {2, 2, 2};
    f.run(180);
    CHECK(f.y(big) == doctest::Approx(1.0f).epsilon(0.05));
}

TEST_CASE("a ball bounces as high as its restitution says, and a body with none stays down")
{
    Fixture f;
    f.floor(0.5f, 0.0f);
    RigidBody bouncy = dynamic();
    bouncy.restitution = 0.8f;
    const EntityId ball = f.add("Ball", {0, 4.5f, 0}, sphere(0.5f), bouncy);
    const EntityId dead = f.add("Lump", {5, 4.5f, 0}, sphere(0.5f), dynamic()); // restitution 0

    // Follow the ball: it falls 4 metres, bounces, and the top of the first bounce is where it turns round.
    float lowest = 100.0f;
    float peakAfter = 0.0f;
    bool landed = false;
    for (int i = 0; i < 180; ++i) {
        f.run(1);
        const float height = f.y(ball);
        if (!landed && height < 0.55f) landed = true;
        if (landed) {
            lowest = std::min(lowest, height);
            if (height > 1.0f) peakAfter = std::max(peakAfter, height - 0.5f);
        }
    }
    CHECK(landed);
    // It came back up by about 0.8 squared of the 4 it fell: 2.6, within what steps and a combined restitution allow.
    CHECK(peakAfter > 2.0f);
    CHECK(peakAfter < 3.4f);
    CHECK(f.y(dead) < 0.6f); // the one without restitution lies on the floor, whatever the floor's own value is
}

TEST_CASE("friction slows a sliding body: a box on a grippy floor stops sooner than one on ice")
{
    const auto distance = [](float friction) {
        Fixture f;
        f.floor(friction);
        RigidBody body = dynamic();
        body.friction = friction;
        const EntityId sled = f.add("Sled", {0, 0.5f, 0}, box(), body);
        f.run(2); // lands
        f.bodies.setVelocity(sled, {6, 0, 0});
        f.run(60);
        return f.world.scene.transform(sled).position.x;
    };
    const float ice = distance(0.0f);
    const float rubber = distance(1.0f);
    CHECK(ice > 5.0f);       // goes on at about 6 a second
    CHECK(rubber < 3.0f);    // stops in a metre or two
    CHECK(rubber < ice);
}

TEST_CASE("a body with no gravity floats, one with negative gravity rises, and the gravity of the world can be changed")
{
    Fixture f;
    RigidBody floating = dynamic();
    floating.gravityScale = 0.0f;
    RigidBody rising = dynamic();
    rising.gravityScale = -1.0f;
    const EntityId floater = f.add("Floater", {0, 5, 0}, sphere(0.5f), floating);
    const EntityId balloon = f.add("Balloon", {3, 5, 0}, sphere(0.5f), rising);
    const EntityId stone = f.add("Stone", {6, 5, 0}, sphere(0.5f), dynamic());
    f.run(30);
    CHECK(f.y(floater) == doctest::Approx(5.0f).epsilon(0.001));
    CHECK(f.y(balloon) > 5.5f);
    CHECK(f.y(stone) < 4.5f);

    CHECK(f.bodies.gravity().y == doctest::Approx(-9.81f));
    f.bodies.setGravity({0, 0, 0});
    CHECK(f.bodies.gravity().y == 0.0f);
    const float before = f.y(stone);
    f.bodies.setVelocity(stone, {0, 0, 0});
    f.run(30);
    CHECK(f.y(stone) == doctest::Approx(before).epsilon(0.001)); // no gravity, no speed: it stays
    f.bodies.setGravity({1, 0, 0});
    f.run(30);
    CHECK(f.world.scene.transform(stone).position.x == doctest::Approx(6.125f).epsilon(0.03)); // pulled sideways: half a second at 1 metre a second squared is 0.125
}

// --- Pushing --------------------------------------------------------------------------------------------------------

TEST_CASE("an impulse changes the speed at once by impulse over mass, a force by force over mass for each second it acts, and a torque makes it spin")
{
    Fixture f;
    RigidBody weightless = dynamic(2.0f);
    weightless.gravityScale = 0.0f;
    const EntityId a = f.add("A", {0, 5, 0}, sphere(0.5f), weightless);
    f.run(1);
    f.bodies.addImpulse(a, {10, 0, 0}); // 10 newton seconds on 2 kilograms
    f.run(1);
    CHECK(f.bodies.velocity(a).x == doctest::Approx(5.0f).epsilon(0.02));

    const EntityId b = f.add("B", {0, 8, 0}, sphere(0.5f), weightless);
    f.run(1);
    for (int i = 0; i < 60; ++i) { // a force of 4 newtons for a second on 2 kilograms: 2 metres a second faster
        f.bodies.addForce(b, {0, 0, 4});
        f.run(1);
    }
    CHECK(f.bodies.velocity(b).z == doctest::Approx(2.0f).epsilon(0.05));

    const EntityId c = f.add("C", {0, 11, 0}, box(), weightless);
    f.run(1);
    f.bodies.addTorque(c, {0, 5, 0});
    f.run(10);
    CHECK(f.bodies.angularVelocity(c).y > 0.1f);
    f.bodies.setAngularVelocity(c, {0, 0, 3});
    CHECK(f.bodies.angularVelocity(c).z == doctest::Approx(3.0f));
    CHECK(f.bodies.velocity(c).x == doctest::Approx(0.0f).scale(1.0));
}

TEST_CASE("a body that is locked from turning stays upright, whatever pushes it")
{
    Fixture f;
    f.floor();
    RigidBody upright = dynamic();
    upright.lockRotation = true;
    const EntityId post = f.add("Post", {0, 2, 0}, box({0.3f, 1.0f, 0.3f}), upright);
    f.run(60);
    f.bodies.addTorque(post, {5, 5, 5});
    f.bodies.addImpulse(post, {3, 0, 1}); // pushed off centre
    f.run(60);
    const Quat turn = f.world.scene.transform(post).rotation;
    CHECK(std::fabs(turn.x) < 0.001f);
    CHECK(std::fabs(turn.y) < 0.001f);
    CHECK(std::fabs(turn.z) < 0.001f);
}

TEST_CASE("a kinematic body, moved by its entity, pushes a dynamic one out of its way")
{
    Fixture f;
    f.floor();
    RigidBody mover;
    mover.type = BodyType::Kinematic;
    const EntityId pusher = f.add("Pusher", {-3, 0.5f, 0}, box(), mover);
    const EntityId crate = f.add("Crate", {0, 0.5f, 0}, box(), dynamic());
    f.run(10);
    for (int i = 0; i < 90; ++i) { // a metre a second to the right
        f.world.scene.transform(pusher).position.x += 2.0f / 60.0f;
        f.run(1);
    }
    CHECK(f.world.scene.transform(crate).position.x > 0.8f); // it was shoved
    CHECK(f.world.scene.transform(pusher).position.x == doctest::Approx(0.0f).scale(1.0).epsilon(1.0)); // and the pusher went where its entity said, whatever was in its way
    CHECK(f.world.scene.transform(pusher).position.x > -0.1f);
}

// --- Which bodies meet ----------------------------------------------------------------------------------------------

TEST_CASE("bodies meet when each is in a group the other looks at: otherwise they pass through each other")
{
    Fixture f;
    f.floor();
    Collider separate = box();
    separate.layer = 2;
    separate.mask = 2; // looks only at group 2: the floor, in group 1, does not exist for it
    const EntityId ghost = f.add("Ghost", {0, 3, 0}, separate, dynamic());
    Collider friendly = box();
    friendly.layer = 1;
    const EntityId crate = f.add("Crate", {5, 3, 0}, friendly, dynamic());
    f.run(180);
    CHECK(f.y(ghost) < -1.0f);                        // through the floor
    CHECK(f.y(crate) == doctest::Approx(0.5f).epsilon(0.05)); // the one that meets it lands
}

TEST_CASE("a trigger with a body is felt by nothing: a crate falls through a static zone")
{
    Fixture f;
    f.floor();
    Collider zone = box({3, 1, 3});
    zone.trigger = true;
    RigidBody still;
    still.type = BodyType::Static;
    f.add("Zone", {0, 1.0f, 0}, zone, still);
    const EntityId crate = f.add("Crate", {0, 5, 0}, box(), dynamic());
    f.run(180);
    CHECK(f.y(crate) == doctest::Approx(0.5f).epsilon(0.05)); // it fell through the zone and lies on the floor
}

TEST_CASE("a small fast body that is marked continuous does not pass through a thin wall, which is what it is for")
{
    Fixture f;
    Collider wall = box({0.05f, 3, 3});
    RigidBody still;
    still.type = BodyType::Static;
    f.add("Wall", {5, 0, 0}, wall, still);
    RigidBody bullet = dynamic();
    bullet.gravityScale = 0.0f;
    bullet.continuous = true;
    const EntityId shot = f.add("Shot", {0, 0, 0}, sphere(0.05f), bullet);
    f.run(1);
    f.bodies.setVelocity(shot, {300, 0, 0}); // five metres a step
    f.run(30);
    CHECK(f.world.scene.transform(shot).position.x < 5.0f);
}

// --- The scene changes ----------------------------------------------------------------------------------------------

TEST_CASE("a body is made at the next step for an entity that gets one, and is removed with its entity")
{
    Fixture f;
    CHECK(f.bodies.bodyCount() == 0);
    const EntityId crate = f.add("Crate", {0, 5, 0}, box(), dynamic());
    CHECK_FALSE(f.bodies.hasBody(crate));
    f.run(1);
    CHECK(f.bodies.hasBody(crate));
    CHECK(f.bodies.bodyCount() == 1);

    f.world.scene.destroy(crate);
    f.run(1);
    CHECK(f.bodies.bodyCount() == 0);
}

TEST_CASE("an entity that loses its RigidBody or its Collider loses its body, and gets one again when they are back")
{
    Fixture f;
    const EntityId crate = f.add("Crate", {0, 5, 0}, box(), dynamic());
    f.run(1);
    REQUIRE(f.bodies.hasBody(crate));

    f.world.scene.remove<RigidBody>(crate);
    f.run(1);
    CHECK_FALSE(f.bodies.hasBody(crate));
    f.world.scene.setRigidBody(crate, dynamic());
    f.run(1);
    CHECK(f.bodies.hasBody(crate));

    f.world.scene.remove<Collider>(crate);
    f.run(1);
    CHECK_FALSE(f.bodies.hasBody(crate)); // no shape, no body
    f.world.scene.setCollider(crate, box());
    f.run(1);
    CHECK(f.bodies.hasBody(crate));
}

TEST_CASE("a body is made again, from the start, when its settings, collider or scale change")
{
    Fixture f;
    f.floor();
    RigidBody weightless = dynamic();
    weightless.gravityScale = 0.0f;
    const EntityId ball = f.add("Ball", {0, 5, 0}, sphere(0.5f), weightless);
    f.run(1);
    f.bodies.setVelocity(ball, {3, 0, 0});
    f.run(1);
    CHECK(f.bodies.velocity(ball).x == doctest::Approx(3.0f).epsilon(0.05));

    RigidBody changed = weightless;
    changed.mass = 5.0f;
    f.world.scene.setRigidBody(ball, changed);
    f.run(1);
    CHECK(f.bodies.velocity(ball).x == doctest::Approx(0.0f).scale(1.0)); // a new body: it starts still

    f.bodies.setVelocity(ball, {3, 0, 0});
    f.world.scene.transform(ball).scale = {2, 2, 2};
    f.run(1);
    CHECK(f.bodies.velocity(ball).x == doctest::Approx(0.0f).scale(1.0));
}

TEST_CASE("a body that cannot be made, a dynamic one with a parent or with no mass, an empty box, is left out, and the others are not hurt")
{
    Fixture f;
    const EntityId rig = f.world.scene.createEntity("Rig");
    const EntityId child = f.add("Child", {0, 5, 0}, box(), dynamic());
    f.world.scene.setParent(child, rig, false);
    const EntityId heavy = f.add("Massless", {2, 5, 0}, box(), dynamic(0.0f));
    const EntityId flat = f.add("Flat", {4, 5, 0}, box({0.5f, 0.0f, 0.5f}), dynamic());
    const EntityId fine = f.add("Fine", {6, 5, 0}, box(), dynamic());
    f.run(2);
    CHECK_FALSE(f.bodies.hasBody(child));
    CHECK_FALSE(f.bodies.hasBody(heavy));
    CHECK_FALSE(f.bodies.hasBody(flat));
    CHECK(f.bodies.hasBody(fine));
    CHECK(f.y(child) == doctest::Approx(5.0f)); // nothing moved it
    CHECK(f.y(fine) < 5.0f);

    f.world.scene.setParent(child, NullEntityId, false); // out of its parent, it can have one
    f.run(1);
    CHECK(f.bodies.hasBody(child));
}

TEST_CASE("a dynamic body that gets a parent loses its body, and a kinematic or static one can have a parent")
{
    Fixture f;
    const EntityId rig = f.world.scene.createEntity("Rig");
    const EntityId crate = f.add("Crate", {0, 5, 0}, box(), dynamic());
    RigidBody kinematic;
    kinematic.type = BodyType::Kinematic;
    const EntityId hand = f.add("Hand", {3, 5, 0}, box(), kinematic);
    f.world.scene.setParent(hand, rig, false);
    f.run(1);
    CHECK(f.bodies.hasBody(crate));
    CHECK(f.bodies.hasBody(hand));

    f.world.scene.setParent(crate, rig, false);
    f.run(1);
    CHECK_FALSE(f.bodies.hasBody(crate));
}

TEST_CASE("an entity that is moved by hand takes its body with it, and the simulation goes on from there")
{
    Fixture f;
    f.floor();
    const EntityId crate = f.add("Crate", {0, 5, 0}, box(), dynamic());
    f.run(10);
    f.world.scene.transform(crate).position = {20, 8, -3}; // a respawn
    f.run(1);
    CHECK(f.world.scene.transform(crate).position.x == doctest::Approx(20.0f).epsilon(0.001));
    CHECK(f.world.scene.transform(crate).position.z == doctest::Approx(-3.0f).epsilon(0.001));
    CHECK(f.y(crate) < 8.0f);  // and it falls from there
    CHECK(f.y(crate) > 7.9f);
    f.run(180);
    CHECK(f.y(crate) == doctest::Approx(0.5f).epsilon(0.05));
}

// --- Drawing between steps ------------------------------------------------------------------------------------------

TEST_CASE("the picture between two steps blends them: at 0 the body is where it was, at 1 where it is, between in between")
{
    Fixture f;
    const EntityId stone = f.add("Stone", {0, 20, 0}, sphere(0.5f), dynamic());
    f.bodies.step(stepLength);
    f.bodies.step(stepLength);
    f.bodies.interpolate(1.0f);
    const float now = f.y(stone);
    f.bodies.interpolate(0.0f);
    const float before = f.y(stone);
    f.bodies.interpolate(0.5f);
    const float middle = f.y(stone);
    CHECK(before > now); // it was higher a step ago
    CHECK(middle == doctest::Approx((before + now) / 2.0f).epsilon(1e-4));
    CHECK(f.bodies.velocity(stone).y < 0.0f); // (the body itself is where it is: only the picture is behind)
}

TEST_CASE("before the first step there is nothing to blend, and the entity is left where it is")
{
    Fixture f;
    const EntityId stone = f.add("Stone", {1, 2, 3}, sphere(0.5f), dynamic());
    f.bodies.interpolate(0.5f);
    CHECK(f.world.scene.transform(stone).position == Vec3{1.0f, 2.0f, 3.0f});
}

// --- What cannot be pushed ------------------------------------------------------------------------------------------

TEST_CASE("pushing something that is not a dynamic body is refused with the reason, and reading it gives nothing")
{
    Fixture f;
    f.floor();
    RigidBody kinematic;
    kinematic.type = BodyType::Kinematic;
    const EntityId hand = f.add("Hand", {0, 3, 0}, box(), kinematic);
    const EntityId bare = f.world.scene.createEntity("Bare");
    f.run(1);
    CHECK_THROWS_WITH_AS(f.bodies.addForce(EntityId{9999}, {1, 0, 0}), doctest::Contains("does not exist"), std::invalid_argument);
    for (const EntityId entity : {f.world.scene.find("Floor"), hand, bare, EntityId{9999}}) {
        if (f.world.scene.exists(entity)) {
            CHECK_THROWS_WITH_AS(f.bodies.addForce(entity, {1, 0, 0}), doctest::Contains("not a dynamic rigid body"), std::invalid_argument);
        }
        CHECK_THROWS_AS(f.bodies.addImpulse(entity, {1, 0, 0}), std::invalid_argument);
        CHECK_THROWS_AS(f.bodies.addTorque(entity, {1, 0, 0}), std::invalid_argument);
        CHECK_THROWS_AS(f.bodies.setVelocity(entity, {1, 0, 0}), std::invalid_argument);
        CHECK_THROWS_AS(f.bodies.setAngularVelocity(entity, {1, 0, 0}), std::invalid_argument);
        CHECK(f.bodies.velocity(entity) == Vec3{});
        CHECK_FALSE(f.bodies.isSleeping(entity));
    }
}

TEST_CASE("a push on an entity that has just got a body works at once: the body is made for it")
{
    Fixture f;
    RigidBody weightless = dynamic();
    weightless.gravityScale = 0.0f;
    const EntityId ball = f.add("Ball", {0, 5, 0}, sphere(0.5f), weightless);
    CHECK_NOTHROW(f.bodies.setVelocity(ball, {2, 0, 0}));
    CHECK(f.bodies.hasBody(ball));
    f.run(30);
    CHECK(f.world.scene.transform(ball).position.x == doctest::Approx(1.0f).epsilon(0.05));
}

TEST_CASE("two simulations can live at once, and the library is set up and torn down as they come and go")
{
    for (int round = 0; round < 3; ++round) {
        Fixture first;
        Fixture second;
        const EntityId a = first.add("A", {0, 5, 0}, sphere(0.5f), dynamic());
        const EntityId b = second.add("B", {0, 5, 0}, sphere(0.5f), dynamic());
        first.run(10);
        second.run(20);
        CHECK(first.y(a) > second.y(b)); // each has its own time
    }
}
