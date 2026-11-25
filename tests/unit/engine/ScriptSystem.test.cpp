// Tests of ScriptSystem.
#include <doctest/doctest.h>

#include "NullWorld.hpp"
#include "engine/ScriptSystem.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the registry creates scripts by name and explains unknown names")
{
    ScriptRegistryImpl registry;
    registerBuiltinScripts(registry);
    ParamsImpl params;

    CHECK(registry.has("Spin"));
    CHECK(registry.has("Orbit"));
    CHECK(registry.has("FlyCamera"));
    CHECK_FALSE(registry.has("Dance"));
    Script* spin = registry.create("Spin", params);
    CHECK(spin != nullptr);
    spin->destroy();

    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Unknown script 'Dance'"), std::out_of_range);
    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Spin"), std::out_of_range);
}

TEST_CASE("a script receives the time of each frame")
{
    class Recorder final : public Script {
    public:
        double* delta;
        explicit Recorder(double* d) : delta(d) {}
        void onUpdate(ScriptContext& context) override { *delta = context.deltaTime; }
    };

    World world;
    double lastDelta = 0.0;
    world.scene.addScript<Recorder>(world.scene.createEntity("Thing"), &lastDelta);
    world.update(0.016, 0.016);
    world.update(0.010, 0.026);
    CHECK(lastDelta == doctest::Approx(0.010));
}

TEST_CASE("Spin turns an entity as a pure function of time")
{
    World world;
    ParamsImpl params;
    params.set("speed", 90.0); // degrees per second
    params.set("axis", Vec3::unitY());
    const Entity entity = world.scene.createEntity("Wheel");
    world.addScript(entity, "Spin", params);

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
    ParamsImpl params;
    params.set("center", Vec3{1.0f, 5.0f, 0.0f});
    params.set("radius", 2.0);
    params.set("speed", 90.0);
    const Entity entity = world.scene.createEntity("Moon");
    world.addScript(entity, "Orbit", params);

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
    const Entity camera = world.scene.createEntity("Camera");
    ParamsImpl params;
    params.set("moveSpeed", 4.0);
    world.addScript(camera, "FlyCamera", params);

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
