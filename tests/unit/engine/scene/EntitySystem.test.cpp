// Tests of EntitySystem: the entity types by name, their settings and the ones that come with the engine, and how the hooks are run.
#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>
#include "fixtures/NullWorld.hpp"
#include "engine/scene/EntitySystem.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the registry creates entity objects by name and explains unknown names")
{
    EntityTypeRegistry registry;
    registerBuiltinEntities(registry);
    PropertiesImpl params;

    CHECK(registry.has("Spin"));
    CHECK(registry.has("Orbit"));
    CHECK(registry.has("FlyCamera"));
    CHECK_FALSE(registry.has("Dance"));
    Entity* spin = registry.create("Spin", params);
    CHECK(spin != nullptr);
    spin->release();

    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Unknown entity type 'Dance'"), std::out_of_range);
    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Spin"), std::out_of_range);
}

TEST_CASE("an entity receives the time of each frame")
{
    class Recorder final : public Entity {
    public:
        double* delta;
        explicit Recorder(double* d) : delta(d) {}
        void onUpdate() override { *delta = deltaTime(); }
    };

    World world;
    double lastDelta = 0.0;
    world.scene.attach<Recorder>(world.scene.createEntity("Thing"), &lastDelta);
    world.update(0.016, 0.016);
    world.update(0.010, 0.026);
    CHECK(lastDelta == doctest::Approx(0.010));
}

TEST_CASE("Spin turns an entity as a pure function of time")
{
    World world;
    PropertiesImpl params;
    params.set("speed", 90.0); // degrees per second
    params.set("axis", Vec3::unitY());
    const EntityId entity = world.scene.createEntity("Wheel");
    world.attach(entity, "Spin", params);

    world.update(0.0, 0.0);
    CHECK(world.scene.transform(entity).forward().z == doctest::Approx(-1.0f));
    world.update(0.0, 1.0); // 90 degrees about Y: facing -X
    CHECK(world.scene.transform(entity).forward().x == doctest::Approx(-1.0f));
    world.update(0.0, 2.0); // 180 degrees: facing +Z
    CHECK(world.scene.transform(entity).forward().z == doctest::Approx(1.0f));
    world.update(0.0, 1.0); // going back in time gives the same pose again
    CHECK(world.scene.transform(entity).forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("Orbit moves an entity on a circle around its centre")
{
    World world;
    PropertiesImpl params;
    params.set("center", Vec3{1.0f, 5.0f, 0.0f});
    params.set("radius", 2.0);
    params.set("speed", 90.0);
    const EntityId entity = world.scene.createEntity("Moon");
    world.attach(entity, "Orbit", params);

    world.update(0.0, 0.0);
    CHECK(world.scene.transform(entity).position.x == doctest::Approx(3.0f));
    world.update(0.0, 1.0); // a quarter of a turn
    const Vec3 position = world.scene.transform(entity).position;
    CHECK(position.x == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(position.z == doctest::Approx(2.0f));
    CHECK(position.y == doctest::Approx(5.0f));
}

TEST_CASE("FlyCamera moves with the keys and looks around with the mouse")
{
    World world;
    const EntityId camera = world.scene.createEntity("Camera");
    PropertiesImpl params;
    params.set("moveSpeed", 4.0);
    world.attach(camera, "FlyCamera", params);

    world.update(0.0, 0.0); // start

    world.input.keyEvent(Key::W, true); // half a second at 4 units per second forward (-Z) is 2 units
    world.update(0.5, 0.5);
    CHECK(world.scene.transform(camera).position.z == doctest::Approx(-2.0f));
    CHECK(world.scene.transform(camera).position.x == doctest::Approx(0.0f));
    world.input.keyEvent(Key::W, false);

    world.input.newFrame(); // mouse movement without the right button does nothing
    world.input.cursorEvent(100.0, 100.0);
    world.input.cursorEvent(200.0, 100.0);
    world.update(0.0, 0.5);
    CHECK(world.scene.transform(camera).forward().z == doctest::Approx(-1.0f));

    world.input.newFrame(); // with the right button held, moving right turns the camera right
    world.input.mouseButtonEvent(MouseButton::Right, true);
    world.input.cursorEvent(1100.0, 100.0);
    world.update(0.0, 0.6);
    CHECK(world.scene.transform(camera).forward().x > 0.5f);
}

TEST_CASE("entity settings come back as the type they were set with, and as the fallback for anything else")
{
    PropertiesImpl params;
    params.set("speed", 2.5);
    params.set("center", Vec3{1, 2, 3});
    params.set("axis", std::string("y"));

    CHECK(params.number("speed", 0.0) == 2.5);
    CHECK(params.vec3("center", Vec3{}).z == 3.0f);
    CHECK(std::string(params.text("axis", "x")) == "y");

    CHECK(params.number("missing", 7.0) == 7.0);
    CHECK(params.vec3("missing", Vec3{9, 9, 9}).x == 9.0f);
    CHECK(std::string(params.text("missing", "fallback")) == "fallback");

    CHECK(params.number("axis", 5.0) == 5.0);                    // a text is not a number
    CHECK(params.vec3("speed", Vec3{4, 4, 4}).y == 4.0f);        // a number is not a vector
    CHECK(std::string(params.text("speed", "none")) == "none");  // a number is not a text
}

TEST_CASE("the registry lists its types by name, in order, and knows which exist")
{
    EntityTypeRegistry registry;
    CHECK(registry.names().empty());
    registerBuiltinEntities(registry);
    const std::vector<std::string> names = registry.names();
    REQUIRE(names.size() >= 3);
    CHECK(std::is_sorted(names.begin(), names.end()));
    for (const char* builtin : {"Spin", "Orbit", "FlyCamera"}) {
        CHECK(registry.has(builtin));
        CHECK(std::find(names.begin(), names.end(), builtin) != names.end());
    }
    CHECK_FALSE(registry.has("Nothing"));
}

TEST_CASE("Orbit can also turn the entity while it moves, when it has a spin")
{
    World world;
    const EntityId entity = world.scene.createEntity("Spinning moon");
    PropertiesImpl params;
    params.set("radius", 1.0);
    params.set("speed", 0.0);
    params.set("spin", 90.0);
    world.attach(entity, "Orbit", params);
    world.update(0.0, 1.0); // one second at 90 degrees a second: a quarter turn about Y
    const Vec3 forward = world.scene.transform(entity).forward();
    CHECK(forward.x == doctest::Approx(-1.0f).epsilon(1e-4));
}

namespace {

    class Stepper final : public Entity {
    public:
        explicit Stepper(std::vector<std::string>* log) : log_(log) {}
        void onStart() override { log_->push_back("start"); }
        void onFixedUpdate() override { log_->push_back("fixed"); }
        void onUpdate() override { log_->push_back("update"); }

    private:
        std::vector<std::string>* log_;
    };

} // namespace

TEST_CASE("fixed updates are run for the entities that have started, the number of times asked for")
{
    World world;
    std::vector<std::string> log;
    world.scene.attach<Stepper>(world.scene.createEntity("Stepper"), &log);

    runFixedUpdates(world.scene, 2);
    CHECK(log.empty()); // not started yet: onStart comes first, in the frame's update

    world.update(0.016, 0.016);
    CHECK(log == std::vector<std::string>{"start", "update"});
    log.clear();

    runFixedUpdates(world.scene, 3);
    CHECK(log == std::vector<std::string>{"fixed", "fixed", "fixed"});
    log.clear();
    runFixedUpdates(world.scene, 0);
    CHECK(log.empty());
}

TEST_CASE("an entity that destroys itself in a fixed update is gone after the steps, and the others go on")
{
    class Quitter final : public Entity {
    public:
        void onFixedUpdate() override { destroy(); }
    };
    World world;
    std::vector<std::string> log;
    const EntityId quitter = world.scene.createEntity("Quitter");
    world.scene.attach<Quitter>(quitter);
    world.scene.attach<Stepper>(world.scene.createEntity("Stepper"), &log);
    world.update(0.016, 0.016); // both start

    log.clear();
    runFixedUpdates(world.scene, 2);
    CHECK_FALSE(world.scene.exists(quitter));
    CHECK(log == std::vector<std::string>{"fixed", "fixed"});
}
