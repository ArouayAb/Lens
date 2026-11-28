// Tests of RigidBodyWorld: the simulation of rigid bodies, with the real physics library: falling, landing, bouncing, friction, pushing, forces, and how bodies
// are made, remade and removed as the scene changes.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>
#include "fixtures/NullWorld.hpp"
#include "engine/physics/RigidBodyWorld.hpp"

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

TEST_CASE("a spinning body that is drawn between its steps is not taken for one that somebody moved: the simulation is the same however it is drawn")
{
    // Two identical worlds with a body that tumbles as it falls. One is drawn at the end of every step, the other a little behind it (as a frame is, between
    // two steps). What is drawn must not change what is simulated; a body that was moved back to its drawn place every step (and woken) would fall slower and slower.
    const auto simulate = [](float alpha) {
        Fixture f;
        f.floor();
        const EntityId crate = f.add("Crate", {0, 12, 0}, box(), dynamic());
        f.bodies.setAngularVelocity(crate, {2.3f, 1.7f, 3.1f});
        for (int step = 0; step < 90; ++step) {
            f.bodies.step(stepLength);
            f.bodies.interpolate(alpha);
        }
        return std::pair{f.bodies.velocity(crate), f.bodies.isSleeping(crate)};
    };
    const auto [atTheEnd, sleptAtTheEnd] = simulate(1.0f);
    const auto [behind, sleptBehind] = simulate(0.37f);
    CHECK(behind.y == doctest::Approx(atTheEnd.y).epsilon(0.0001)); // the same simulation, so the same numbers
    CHECK(std::fabs(behind.x - atTheEnd.x) < 1e-3f);
    CHECK(std::fabs(behind.z - atTheEnd.z) < 1e-3f);
    CHECK(sleptBehind == sleptAtTheEnd);
    CHECK(atTheEnd.y < -10.0f); // and it really was falling: a second and a half of gravity, not held in place
}

TEST_CASE("a body that falls while it tumbles reaches the floor and goes to sleep, drawn between its steps as in a game")
{
    Fixture f;
    f.floor();
    const EntityId crate = f.add("Crate", {0, 12, 0}, box(), dynamic());
    f.bodies.setAngularVelocity(crate, {2.3f, 1.7f, 3.1f});
    for (int step = 0; step < 600; ++step) {
        f.bodies.step(stepLength);
        f.bodies.interpolate(0.37f);
    }
    CHECK(f.y(crate) < 1.0f); // on the floor, not in the air
    CHECK(f.y(crate) > 0.0f);
    CHECK(f.bodies.isSleeping(crate));
}

TEST_CASE("a body that tumbles in free fall keeps gaining speed: it is never made again, from rest, in the air")
{
    // The scale of a body that is turned is read back from its matrix a rounding step off (0.99999994 for 1). Taken for a change of scale, it made the body again at
    // every step, with no speed, and it hung in the air.
    Fixture f;
    const EntityId crate = f.add("Crate", {0, 200, 0}, box(), dynamic()); // high enough to fall for the whole test
    f.world.scene.transform(crate).scale = {0.9f, 1.3f, 0.7f};
    f.bodies.setAngularVelocity(crate, {2.3f, 1.7f, 3.1f});
    for (int step = 1; step <= 120; ++step) {
        f.bodies.step(stepLength);
        f.bodies.interpolate(0.37f);
        CHECK(f.bodies.velocity(crate).y == doctest::Approx(-9.81f * static_cast<float>(step) / 60.0f).epsilon(0.001));
    }
    CHECK(f.y(crate) < 200.0f - 19.0f); // two seconds of falling is 19.6 metres
}

TEST_CASE("a crowd of tumbling bodies dropped into an arena all come down and settle, none is left hanging in the air")
{
    Fixture f;
    f.floor();
    Collider wall = box({0.5f, 0.5f, 0.5f});
    RigidBody fixed;
    fixed.type = BodyType::Static;
    for (int side = 0; side < 4; ++side) { // four walls, 3 metres high, round a square of 12 metres
        const float x = side < 2 ? (side == 0 ? 6.25f : -6.25f) : 0.0f;
        const float z = side < 2 ? 0.0f : (side == 2 ? 6.25f : -6.25f);
        const EntityId entity = f.add("Wall", {x, 1.5f, z}, wall, fixed);
        f.world.scene.transform(entity).scale = side < 2 ? Vec3{0.5f, 3.0f, 13.0f} : Vec3{13.0f, 3.0f, 0.5f};
    }

    // The same numbers on every machine: a small generator of our own.
    uint32_t state = 12345u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    std::vector<EntityId> crowd;
    for (int i = 0; i < 80; ++i) {
        const float size = random(0.6f, 1.2f);
        const EntityId entity = f.add("Body", {random(-5.0f, 5.0f), random(3.0f, 20.0f), random(-5.0f, 5.0f)}, box(), dynamic());
        f.world.scene.transform(entity).scale = {size, size, size};
        f.bodies.setAngularVelocity(entity, {random(-3.0f, 3.0f), random(-3.0f, 3.0f), random(-3.0f, 3.0f)});
        crowd.push_back(entity);
    }
    for (int step = 0; step < 1800; ++step) { // thirty seconds, drawn a little behind every step as a frame is
        f.bodies.step(stepLength);
        f.bodies.interpolate(0.37f);
    }

    int inTheAir = 0, awake = 0;
    float lowest = 0.0f;
    for (const EntityId entity : crowd) {
        inTheAir += f.y(entity) > 5.0f ? 1 : 0; // higher than a layer of bodies or the top of the walls (3 metres) can explain
        awake += f.bodies.isSleeping(entity) ? 0 : 1;
        lowest = std::min(lowest, f.y(entity));
    }
    CHECK(inTheAir == 0);
    CHECK(lowest > -0.5f); // and none went through the floor
    CHECK(awake < 8);      // nearly everything has settled and gone to sleep
}

namespace {

    // A floor, four walls and `count` tumbling bodies dropped into the arena, made the same way every time (a small generator of our own).
    std::vector<EntityId> fillArena(Fixture& f, int count, uint32_t seed = 12345u)
    {
        f.floor();
        Collider wall = box({0.5f, 0.5f, 0.5f});
        RigidBody fixed;
        fixed.type = BodyType::Static;
        for (int side = 0; side < 4; ++side) {
            const float x = side < 2 ? (side == 0 ? 6.25f : -6.25f) : 0.0f;
            const float z = side < 2 ? 0.0f : (side == 2 ? 6.25f : -6.25f);
            const EntityId entity = f.add("Wall", {x, 1.5f, z}, wall, fixed);
            f.world.scene.transform(entity).scale = side < 2 ? Vec3{0.5f, 3.0f, 13.0f} : Vec3{13.0f, 3.0f, 0.5f};
        }
        uint32_t state = seed;
        const auto random = [&state](float low, float high) {
            state = state * 1664525u + 1013904223u;
            return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        std::vector<EntityId> crowd;
        for (int i = 0; i < count; ++i) {
            const float size = random(0.6f, 1.2f);
            const EntityId entity = f.add("Body", {random(-5.0f, 5.0f), random(3.0f, 12.0f), random(-5.0f, 5.0f)}, box(), dynamic());
            f.world.scene.transform(entity).scale = {size, size, size};
            f.bodies.setAngularVelocity(entity, {random(-3.0f, 3.0f), random(-3.0f, 3.0f), random(-3.0f, 3.0f)});
            crowd.push_back(entity);
        }
        return crowd;
    }

    struct BodyState {
        Vec3 position;
        Quat rotation;
        Vec3 velocity;
        bool operator==(const BodyState&) const = default;
    };

    // Everything the simulation made of the crowd, after `steps` steps at `threads` threads (the thread count changed as `changeAt` says, if it does).
    std::vector<BodyState> simulate(int count, int steps, int threads, int changeAt = -1, int changeTo = 1)
    {
        Fixture f;
        const std::vector<EntityId> crowd = fillArena(f, count);
        f.bodies.setThreads(threads);
        for (int step = 0; step < steps; ++step) {
            if (step == changeAt) f.bodies.setThreads(changeTo);
            f.bodies.step(stepLength);
        }
        f.bodies.interpolate(1.0f);
        std::vector<BodyState> states;
        for (const EntityId entity : crowd) {
            const Transform& place = f.world.scene.transform(entity);
            states.push_back({place.position, place.rotation, f.bodies.velocity(entity)});
        }
        return states;
    }

} // namespace

TEST_CASE("a world starts with the stepping thread alone, and the number of threads is kept, never less than one")
{
    Fixture f;
    CHECK(f.bodies.threads() == 1);
    f.bodies.setThreads(4);
    CHECK(f.bodies.threads() == 4);
    f.bodies.setThreads(4); // again: nothing to do
    CHECK(f.bodies.threads() == 4);
    f.bodies.setThreads(0);
    CHECK(f.bodies.threads() == 1);
    f.bodies.setThreads(-3);
    CHECK(f.bodies.threads() == 1);
}

TEST_CASE("the simulation gives exactly the same bodies with one thread and with many")
{
    const std::vector<BodyState> alone = simulate(150, 240, 1);
    const std::vector<BodyState> two = simulate(150, 240, 2);
    const std::vector<BodyState> many = simulate(150, 240, 8);
    REQUIRE(alone.size() == 150);
    size_t differing = 0;
    for (size_t i = 0; i < alone.size(); ++i) {
        if (!(alone[i] == two[i])) ++differing;
        if (!(alone[i] == many[i])) ++differing;
    }
    CHECK(differing == 0); // bit for bit: position, rotation and velocity of every body
}

TEST_CASE("the same simulation at the same number of threads is the same every time")
{
    const std::vector<BodyState> first = simulate(150, 200, 6);
    const std::vector<BodyState> second = simulate(150, 200, 6);
    CHECK(first == second);
}

TEST_CASE("the number of threads can change while the simulation runs without changing what it makes")
{
    const std::vector<BodyState> steady = simulate(120, 200, 1);
    const std::vector<BodyState> changed = simulate(120, 200, 1, /*changeAt*/ 80, /*changeTo*/ 6);
    const std::vector<BodyState> back = simulate(120, 200, 6, /*changeAt*/ 50, /*changeTo*/ 1);
    CHECK(steady == changed);
    CHECK(steady == back);
}

TEST_CASE("a crowd simulated on many threads settles and goes to sleep like one on a single thread")
{
    Fixture f;
    const std::vector<EntityId> crowd = fillArena(f, 120);
    f.bodies.setThreads(8);
    for (int step = 0; step < 1800; ++step) {
        f.bodies.step(stepLength);
        f.bodies.interpolate(0.37f);
    }
    int awake = 0, inTheAir = 0;
    for (const EntityId entity : crowd) {
        awake += f.bodies.isSleeping(entity) ? 0 : 1;
        inTheAir += f.y(entity) > 5.0f ? 1 : 0;
    }
    CHECK(awake < 8);
    CHECK(inTheAir == 0);
}

TEST_CASE("worlds with threads can be made and destroyed again and again, and a world destroyed while it has workers is not a problem")
{
    for (int round = 0; round < 6; ++round) {
        Fixture f;
        const std::vector<EntityId> crowd = fillArena(f, 20);
        f.bodies.setThreads(2 + round);
        for (int step = 0; step < 10; ++step) f.bodies.step(stepLength);
        CHECK(f.bodies.bodyCount() == 25);
    } // each world, with its workers, goes away here
}

TEST_CASE("an entity that is really turned by hand, even a little, still takes its body with it")
{
    Fixture f;
    f.floor();
    const EntityId crate = f.add("Crate", {0, 0.5f, 0}, box(), dynamic());
    f.run(240); // at rest, asleep
    REQUIRE(f.bodies.isSleeping(crate));
    f.world.scene.transform(crate).rotation = Quat::angleAxis(Angle::degrees(2.0f), Vec3::unitY());
    f.bodies.step(stepLength);
    CHECK_FALSE(f.bodies.isSleeping(crate)); // woken: the body was turned to the entity's new rotation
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

TEST_CASE("the number of bodies the world holds is kept, 4096 to begin with, and never less than one")
{
    Fixture f;
    CHECK(f.bodies.maxBodies() == 4096);
    f.bodies.setMaxBodies(100);
    CHECK(f.bodies.maxBodies() == 100);
    f.bodies.setMaxBodies(0);
    CHECK(f.bodies.maxBodies() == 1);
}

TEST_CASE("a world holds as many bodies as it was given room for: a body beyond that is not made, and more room makes it")
{
    Fixture f;
    f.bodies.setMaxBodies(16);
    std::vector<EntityId> crowd;
    for (int i = 0; i < 20; ++i) crowd.push_back(f.add("Body", {static_cast<float>(i) * 3.0f, 5, 0}, Collider{}, RigidBody{.type = BodyType::Dynamic}));
    f.run(2);
    CHECK(f.bodies.bodyCount() == 16);

    f.bodies.setMaxBodies(64); // the world is made again, with room for all of them
    f.run(2);
    CHECK(f.bodies.bodyCount() == 20);
    f.run(30);
    for (const EntityId entity : crowd) CHECK(f.y(entity) < 5.0f); // and they all fall
}

TEST_CASE("making the world again for another size keeps the gravity, and the same size does nothing")
{
    Fixture f;
    f.bodies.setGravity({0, -3, 0});
    const EntityId ball = f.add("Ball", {0, 10, 0}, Collider{}, RigidBody{.type = BodyType::Dynamic});
    f.run(5);
    f.bodies.setMaxBodies(4096); // the same: the body is still there with its speed
    CHECK(f.bodies.velocity(ball).y < 0.0f);
    f.bodies.setMaxBodies(200);
    CHECK(f.bodies.gravity().y == doctest::Approx(-3.0f));
    f.run(5);
    CHECK(f.bodies.bodyCount() == 1);
    CHECK(f.bodies.velocity(ball).y < 0.0f); // it falls again, from where it was
}
