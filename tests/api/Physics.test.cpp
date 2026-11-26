// Tests of the public API: colliders, rays, overlap tests, moving a character, the events when things touch, and the fixed step. Written as a user of Lens
// would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <lens/lens.hpp>
#include <string>
#include <thread>
#include <vector>
#include "ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    Collider sphere(float radius, bool trigger = false)
    {
        Collider collider;
        collider.shape = ColliderShape::Sphere;
        collider.size = {radius, 0.0f, 0.0f};
        collider.trigger = trigger;
        return collider;
    }

    Collider box(const Vec3& half)
    {
        Collider collider;
        collider.shape = ColliderShape::Box;
        collider.size = half;
        return collider;
    }

    class Toucher final : public Entity {
    public:
        explicit Toucher(std::vector<std::string>* log) : log_(log) {}
        void onTriggerEnter(EntityId other) override { log_->push_back("enter " + std::string(scene().name(other))); }
        void onTriggerStay(EntityId other) override { log_->push_back("stay " + std::string(scene().name(other))); }
        void onTriggerExit(EntityId other) override { log_->push_back("exit " + std::string(scene().exists(other) ? scene().name(other) : "gone")); }
        void onCollisionEnter(EntityId other) override { log_->push_back("bump " + std::string(scene().name(other))); }

    private:
        std::vector<std::string>* log_;
    };

    class Stepper final : public Entity {
    public:
        Stepper(int* steps, double* step) : steps_(steps), step_(step) {}
        void onFixedUpdate() override
        {
            ++*steps_;
            *step_ = fixedDeltaTime();
        }

    private:
        int* steps_;
        double* step_;
    };

} // namespace

TEST_CASE("colliders are parts like the others: set, read, and removed through the scene")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId crate = scene.create("Crate");
    CHECK_FALSE(scene.hasCollider(crate));
    scene.setCollider(crate, box({1, 2, 3}));
    REQUIRE(scene.hasCollider(crate));
    CHECK(scene.collider(crate).size == Vec3{1.0f, 2.0f, 3.0f});
    CHECK(scene.component<Collider>(crate) != nullptr);
    CHECK(scene.remove<Collider>(crate));
    CHECK_FALSE(scene.hasCollider(crate));

    const EntityId coin = scene.create("Coin").setCollider(sphere(0.5f, true));
    CHECK(scene.collider(coin).trigger);
}

TEST_CASE("a ray from the camera through a point on the screen picks what is there")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId camera = scene.create("Camera").setCamera();
    scene.transform(camera).position = {0, 0, 10};
    scene.setActiveCamera(camera);
    const EntityId target = scene.create("Target").setCollider(sphere(1.0f));
    const EntityId other = scene.create("Other").setCollider(sphere(1.0f));
    scene.transform(other).position = {6, 0, 0};

    const Size screen = engine->canvas().size();
    Ray ray;
    REQUIRE(engine->physics().screenRay({screen.width / 2, screen.height / 2}, &ray));
    RayHit hit;
    REQUIRE(engine->physics().raycast(ray, 100.0f, ~0u, &hit));
    CHECK(hit.entity == target);
    CHECK(hit.distance == doctest::Approx(9.0f));

    REQUIRE(engine->physics().screenRay({screen.width * 0.95f, screen.height / 2}, &ray)); // near the right edge: at 10 away that is 3.9 along x, more than the sphere
    CHECK_FALSE(engine->physics().raycast(ray, 100.0f, ~0u, &hit)); // between them: nothing

    scene.setActiveCamera(camera);
    scene.destroy(camera);
    CHECK_FALSE(engine->physics().screenRay({0, 0}, &ray)); // no camera any more
}

TEST_CASE("rays, sphere casts and overlap tests answer from where things are now")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    Physics& physics = engine->physics();
    const EntityId wall = scene.create("Wall").setCollider(box({5, 5, 0.5f}));
    scene.transform(wall).position = {0, 0, -10};
    const EntityId zone = scene.create("Zone").setCollider(sphere(2.0f, true));
    scene.transform(zone).position = {0, 0, -5};

    RayHit hit;
    REQUIRE(physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == wall); // the zone is passed through
    REQUIRE(physics.sphereCast({0, 0, 0}, 1.0f, {0, 0, -1}, 100.0f, ~0u, &hit));
    CHECK(hit.distance == doctest::Approx(8.5f).epsilon(1e-3));

    EntityId found[4];
    CHECK(physics.overlapSphere({0, 0, -5}, 0.5f, ~0u, found, 4) == 1); // the zone is found by an overlap test
    CHECK(found[0] == zone);
    CHECK(physics.overlaps(zone, wall) == false);

    scene.transform(wall).position = {0, 0, -5}; // moved: the answers follow
    CHECK(physics.overlaps(zone, wall));
    REQUIRE(physics.raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.distance == doctest::Approx(4.5f)); // the near face of the wall, now at z = -4.5
}

TEST_CASE("a character moved into a wall stops and slides, and a box cannot be moved")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    Physics& physics = engine->physics();
    const EntityId hero = scene.create("Hero").setCollider(sphere(0.5f));
    const EntityId wall = scene.create("Wall").setCollider(box({0.5f, 3, 30}));
    scene.transform(wall).position = {4, 0, 0};

    MoveResult result;
    REQUIRE(physics.move(hero, {10, 0, 10}, &result));
    CHECK(result.collided);
    CHECK(result.entity == wall);
    CHECK_FALSE(result.grounded);
    CHECK(scene.transform(hero).position.x == doctest::Approx(3.0f).epsilon(0.002));
    CHECK(scene.transform(hero).position.z > 9.0f);

    const EntityId crate = scene.create("Crate").setCollider(box({1, 1, 1}));
    CHECK_FALSE(physics.move(crate, {1, 0, 0}, nullptr));
    CHECK(std::string(lastError()).find("sphere or a capsule") != std::string::npos);
}

TEST_CASE("an entity hears what touches it, once a frame after the entities have run")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    std::vector<std::string> log;
    const EntityId player = scene.create("Player").setCollider(sphere(0.5f));
    scene.attach<Toucher>(player, &log);
    const EntityId coin = scene.create("Coin").setCollider(sphere(0.5f, true));
    scene.transform(coin).position = {5, 0, 0};

    REQUIRE(engine->beginFrame());
    CHECK(log.empty());
    engine->endFrame();

    scene.transform(coin).position = {0.4f, 0, 0};
    REQUIRE(engine->beginFrame());
    CHECK(log == std::vector<std::string>{"enter Coin"});
    engine->endFrame();
    REQUIRE(engine->beginFrame());
    CHECK(log.back() == "stay Coin");
    engine->endFrame();

    scene.destroy(coin); // the coin goes while it is touched: the player is told, and the coin is gone
    REQUIRE(engine->beginFrame());
    CHECK(log.back() == "exit gone");
}

TEST_CASE("solid colliders that overlap are collisions, and colliders in groups that do not look at each other are not heard")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    std::vector<std::string> log;
    const EntityId a = scene.create("A").setCollider(sphere(1.0f));
    scene.attach<Toucher>(a, &log);
    scene.create("B").setCollider(sphere(1.0f)).setMesh(engine->assets().cube()); // overlapping A, in the same group
    Collider apart = sphere(1.0f);
    apart.layer = 8;
    apart.mask = 8;
    scene.create("C").setCollider(apart);

    REQUIRE(engine->beginFrame());
    CHECK(log == std::vector<std::string>{"bump B"});
}

TEST_CASE("a scene file gives entities colliders")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_colliders.json", R"({
        "entities": [
            { "name": "Wall", "transform": { "position": [0, 0, -5] }, "collider": { "shape": "box", "size": [2, 2, 0.5] } },
            { "name": "Zone", "collider": { "shape": "sphere", "size": 1, "trigger": true } }
        ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 2);
    std::filesystem::remove(path);
    RayHit hit;
    REQUIRE(engine->physics().raycast({{0, 0, 0}, {0, 0, -1}}, 100.0f, ~0u, &hit));
    CHECK(hit.entity == engine->scene().find("Wall"));
    CHECK(engine->scene().collider(engine->scene().find("Zone")).trigger);
}

TEST_CASE("fixed updates run at the interval of the clock, as many times as the time that passed asks for")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.clock.fixedStep = 0.002;
    config.clock.maxFixedSteps = 5;
    Ptr<Engine> engine = Engine::create(config);
    int steps = 0;
    double step = 0.0;
    engine->scene().spawn<Stepper>("Stepper", &steps, &step);

    REQUIRE(engine->beginFrame()); // the first frame: the object starts, no time has passed
    engine->endFrame();
    CHECK(steps == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // much more than five steps
    REQUIRE(engine->beginFrame());
    CHECK(steps == 5); // at most five
    CHECK(step == doctest::Approx(0.002));
}
