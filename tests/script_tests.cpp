#include <doctest/doctest.h>

#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <filesystem>
#include <fstream>
#include <lens/engine/Assets.hpp>
#include <lens/engine/PluginManager.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/rhi/null/NullDevice.hpp>

using namespace Lens;
using namespace Lens::Engine;

namespace {

    // A device, assets, a registry with the built-in scripts and an empty scene. The scene is declared last so
    // that it is destroyed first (scripts may refer to the others).
    struct World {
        Rhi::Null::NullDevice device;
        Assets assets{device};
        ScriptRegistry registry;
        Platform::Input input;
        Scene scene;

        World() { registerBuiltinScripts(registry); }
        void update(double deltaTime, double time) { updateScripts(scene, assets, input, deltaTime, time); }
    };

    // Counts how often it is called, so the tests can check the order and the frequency.
    class Counter final : public Script {
    public:
        int* starts;
        int* updates;
        double* lastDelta;
        Counter(int* s, int* u, double* d) : starts(s), updates(u), lastDelta(d) {}
        void onStart(ScriptContext&) override { ++*starts; }
        void onUpdate(ScriptContext& context) override
        {
            ++*updates;
            *lastDelta = context.deltaTime;
        }
    };

    std::filesystem::path writeScene(const std::string& name, const std::string& json)
    {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    }

} // namespace

TEST_CASE("the registry creates scripts by name and explains unknown names")
{
    ScriptRegistry registry;
    registerBuiltinScripts(registry);

    CHECK(registry.has("Spin"));
    CHECK(registry.has("Orbit"));
    CHECK(registry.has("FlyCamera"));
    CHECK_FALSE(registry.has("Dance"));
    CHECK(registry.create("Spin") != nullptr);

    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance")), doctest::Contains("Unknown script 'Dance'"), std::out_of_range);
    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance")), doctest::Contains("Spin"), std::out_of_range); // lists the known ones
}

TEST_CASE("a script starts once and updates every frame with the frame's time")
{
    World world;
    int starts = 0;
    int updates = 0;
    double lastDelta = 0.0;
    const Entity entity = world.scene.createEntity("Thing");
    attachScript(world.scene, entity, "Counter", std::make_unique<Counter>(&starts, &updates, &lastDelta));

    world.update(0.016, 0.016);
    world.update(0.020, 0.036);
    world.update(0.010, 0.046);

    CHECK(starts == 1);
    CHECK(updates == 3);
    CHECK(lastDelta == doctest::Approx(0.010));
}

TEST_CASE("a script attached later starts on its own first frame")
{
    World world;
    int starts = 0, updates = 0;
    double delta = 0.0;
    const Entity entity = world.scene.createEntity("Thing");
    attachScript(world.scene, entity, "Counter", std::make_unique<Counter>(&starts, &updates, &delta));
    world.update(0.1, 0.1);

    attachScript(world.scene, entity, "Counter", std::make_unique<Counter>(&starts, &updates, &delta));
    world.update(0.1, 0.2);

    CHECK(starts == 2);
    CHECK(updates == 3); // first script twice, second script once
}

TEST_CASE("Spin turns an entity as a pure function of time")
{
    World world;
    ScriptParams params;
    params.set("speed", 90.0);                       // degrees per second
    params.set("axis", glm::vec3(0.0f, 1.0f, 0.0f));
    const Entity entity = world.scene.createEntity("Wheel");
    attachScript(world.scene, entity, "Spin", world.registry.create("Spin", params));

    world.update(0.0, 0.0);
    CHECK(world.scene.get<Transform>(entity).forward().z == doctest::Approx(-1.0f)); // not turned yet

    world.update(0.0, 1.0); // 90 degrees about Y: facing -X
    CHECK(world.scene.get<Transform>(entity).forward().x == doctest::Approx(-1.0f));

    world.update(0.0, 2.0); // 180 degrees: facing +Z
    CHECK(world.scene.get<Transform>(entity).forward().z == doctest::Approx(1.0f));

    world.update(0.0, 1.0); // going back in time gives the same pose again
    CHECK(world.scene.get<Transform>(entity).forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("Orbit moves an entity on a circle around its centre")
{
    World world;
    ScriptParams params;
    params.set("center", glm::vec3(1.0f, 5.0f, 0.0f));
    params.set("radius", 2.0);
    params.set("speed", 90.0);
    const Entity entity = world.scene.createEntity("Moon");
    attachScript(world.scene, entity, "Orbit", world.registry.create("Orbit", params));

    world.update(0.0, 0.0);
    CHECK(world.scene.get<Transform>(entity).position.x == doctest::Approx(3.0f)); // centre + radius on X

    world.update(0.0, 1.0); // a quarter of a turn
    const glm::vec3 position = world.scene.get<Transform>(entity).position;
    CHECK(position.x == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(position.z == doctest::Approx(2.0f));
    CHECK(position.y == doctest::Approx(5.0f)); // stays in the horizontal plane
}

TEST_CASE("FlyCamera moves with the keys and looks around with the mouse")
{
    World world;
    const Entity camera = world.scene.createEntity("Camera", Transform{{0.0f, 0.0f, 0.0f}});
    ScriptParams params;
    params.set("moveSpeed", 4.0);
    attachScript(world.scene, camera, "FlyCamera", world.registry.create("FlyCamera", params));

    world.update(0.0, 0.0); // start

    // Hold W for half a second: 4 units per second forward (-Z) is 2 units.
    world.input.keyEvent(Platform::Key::W, true);
    world.update(0.5, 0.5);
    CHECK(world.scene.get<Transform>(camera).position.z == doctest::Approx(-2.0f));
    CHECK(world.scene.get<Transform>(camera).position.x == doctest::Approx(0.0f));
    world.input.keyEvent(Platform::Key::W, false);

    // Mouse movement without the right button does nothing.
    world.input.newFrame();
    world.input.cursorEvent(100.0, 100.0);
    world.input.cursorEvent(200.0, 100.0);
    world.update(0.0, 0.5);
    CHECK(world.scene.get<Transform>(camera).forward().z == doctest::Approx(-1.0f));

    // With the right button held, moving the mouse to the right (+X) turns the camera to the right.
    world.input.newFrame();
    world.input.mouseButtonEvent(Platform::MouseButton::Right, true);
    world.input.cursorEvent(1100.0, 100.0); // 900 more pixels than before
    world.update(0.0, 0.6);
    CHECK(world.scene.get<Transform>(camera).forward().x > 0.5f);
}

TEST_CASE("scripts can create and remove entities, even their own, while they run")
{
    class Spawner final : public Script {
    public:
        void onUpdate(ScriptContext& context) override
        {
            context.scene.createEntity("Child");           // creating while the system iterates is fine
            context.scene.queueDestroy(context.self);      // and so is removing yourself, once everything ran
        }
    };

    World world;
    const Entity spawner = world.scene.createEntity("Spawner");
    attachScript(world.scene, spawner, "Spawner", std::make_unique<Spawner>());

    world.update(0.016, 0.016);

    CHECK_FALSE(world.scene.valid(spawner));
    CHECK(world.scene.find("Child") != NullEntity);
    CHECK(world.scene.entityCount() == 1);
}

TEST_CASE("the demo scene file loads with its entities, camera, light and scripts")
{
    World world;
    const size_t created = loadScene(LENS_RESOURCE_DIR "/scenes/demo.json", world.scene, world.assets, world.registry);

    CHECK(created == 5);
    CHECK(world.scene.find("Floor") != NullEntity);
    CHECK(world.scene.get<Transform>(world.scene.find("Floor")).scale.x == doctest::Approx(7.0f));

    const Entity camera = world.scene.find("Camera");
    CHECK(world.scene.activeCamera() == camera);
    CHECK(world.scene.get<Transform>(camera).forward().y < 0.0f); // tilted down towards the scene

    CHECK(world.scene.has<DirectionalLight>(world.scene.find("Sun")));
    REQUIRE(world.scene.has<Scripts>(world.scene.find("Spinning cube")));
    CHECK(world.scene.get<Scripts>(world.scene.find("Spinning cube")).entries[0].type == "Spin");
    CHECK(world.scene.get<Transform>(world.scene.find("Circling cube")).scale.x == doctest::Approx(0.4f)); // a single number scales all axes
}

TEST_CASE("a scene file can place a glTF model and define a material from an image")
{
    World world;
    const auto path = writeScene("lens_test_scene_model.json", R"({
        "materials": [ { "name": "wood", "image": ")" LENS_RESOURCE_DIR R"(/models/checker.png" } ],
        "models": [ { "file": ")" LENS_RESOURCE_DIR R"(/models/sample.gltf", "transform": { "position": [0, 0, 5] } } ],
        "entities": [ { "name": "Box", "mesh": "cube", "material": "wood" } ]
    })");

    const size_t created = loadScene(path, world.scene, world.assets, world.registry);
    std::filesystem::remove(path);

    CHECK(created == 3); // two model parts plus the box
    CHECK(world.assets.findMaterial("wood").valid());
    CHECK(world.scene.get<Transform>(world.scene.find("Pyramid")).position.z == doctest::Approx(5.0f)); // the model was placed at z = 5
}

TEST_CASE("scene file errors name the file and the problem")
{
    World world;

    SUBCASE("unknown mesh") {
        const auto path = writeScene("lens_test_bad_mesh.json", R"({ "entities": [ { "name": "A", "mesh": "dragon" } ] })");
        CHECK_THROWS_WITH_AS(static_cast<void>(loadScene(path, world.scene, world.assets, world.registry)),
                             doctest::Contains("unknown mesh 'dragon'"), std::runtime_error);
        std::filesystem::remove(path);
    }
    SUBCASE("unknown script") {
        const auto path = writeScene("lens_test_bad_script.json", R"({ "entities": [ { "name": "A", "scripts": [ { "type": "Dance" } ] } ] })");
        CHECK_THROWS_WITH_AS(static_cast<void>(loadScene(path, world.scene, world.assets, world.registry)),
                             doctest::Contains("Unknown script 'Dance'"), std::runtime_error);
        std::filesystem::remove(path);
    }
    SUBCASE("broken JSON") {
        const auto path = writeScene("lens_test_broken.json", R"({ "entities": [ )");
        CHECK_THROWS_WITH_AS(static_cast<void>(loadScene(path, world.scene, world.assets, world.registry)),
                             doctest::Contains("lens_test_broken.json"), std::runtime_error);
        std::filesystem::remove(path);
    }
    SUBCASE("a vector with the wrong length") {
        const auto path = writeScene("lens_test_bad_vec.json", R"({ "entities": [ { "transform": { "position": [1, 2] } } ] })");
        CHECK_THROWS_WITH_AS(static_cast<void>(loadScene(path, world.scene, world.assets, world.registry)),
                             doctest::Contains("[x, y, z]"), std::runtime_error);
        std::filesystem::remove(path);
    }
    SUBCASE("a missing file") {
        CHECK_THROWS_WITH_AS(static_cast<void>(loadScene("/no/such/scene.json", world.scene, world.assets, world.registry)),
                             doctest::Contains("scene.json"), std::runtime_error);
    }
}

TEST_CASE("a plugin adds a script that scenes can use, and unloads cleanly")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    Platform::Input input;

    // Order matters. Things are destroyed in reverse order, and plugin code must still exist while anything it
    // created is destroyed: the scene (scripts), then the registry (script factories), then the plugin manager.
    PluginManager plugins;
    ScriptRegistry registry;
    Scene scene;
    registerBuiltinScripts(registry);
    PluginContext context{registry, assets, scene};

    CHECK_FALSE(registry.has("Wobble"));
    plugins.load(LENS_EXAMPLE_PLUGIN, context);
    CHECK(plugins.count() == 1);
    REQUIRE(registry.has("Wobble"));

    const auto path = writeScene("lens_test_plugin_scene.json", R"({ "entities": [
        { "name": "Jelly", "mesh": "cube", "transform": { "scale": 2 }, "scripts": [ { "type": "Wobble", "amount": 0.5, "speed": 1 } ] } ] })");
    loadScene(path, scene, assets, registry);
    std::filesystem::remove(path);

    const Entity jelly = scene.find("Jelly");
    updateScripts(scene, assets, input, 0.0, 0.0);
    CHECK(scene.get<Transform>(jelly).scale.y == doctest::Approx(2.0f)); // sin(0) = 0: original size

    updateScripts(scene, assets, input, 0.0, 1.5707963); // a quarter wave: sin = 1, stretched by 50 percent
    CHECK(scene.get<Transform>(jelly).scale.y == doctest::Approx(3.0f));
    CHECK(scene.get<Transform>(jelly).scale.x == doctest::Approx(1.5f)); // squashed sideways
}

TEST_CASE("loading something that is not a plugin fails with a clear message")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    PluginManager plugins;
    ScriptRegistry registry;
    Scene scene;
    PluginContext context{registry, assets, scene};

    CHECK_THROWS_WITH_AS(static_cast<void>(plugins.load("/no/such/plugin.so", context)),
                         doctest::Contains("Cannot load plugin"), std::runtime_error);
    CHECK(plugins.count() == 0);
}
