// Tests written exactly as a user of Lens would write them: only the public headers (include/lens/) and the shared
// library. Nothing from src/ is visible here. Most run headless on the null backend, so no GPU is needed;
// the picture tests use Vulkan and skip themselves when there is no GPU.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <lens/lens.hpp>
#include <string>

using namespace Lens;

namespace {

    const char* const sampleModel = LENS_RESOURCE_DIR "/models/sample.gltf";
    const char* const demoScene = LENS_RESOURCE_DIR "/scenes/demo.json";

    Ptr<Engine> makeNullEngine(double fixedTime = 0.0)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Null;
        config.useFixedTime = true;
        config.fixedTime = fixedTime;
        return Engine::create(config);
    }

    std::filesystem::path writeScene(const std::string& name, const std::string& json)
    {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    }

    // Counts how often it is called, so the tests can check the order and the frequency.
    class Counter final : public Script {
    public:
        Counter(int* starts, int* updates) : starts_(starts), updates_(updates) {}
        void onStart(ScriptContext&) override { ++*starts_; }
        void onUpdate(ScriptContext&) override { ++*updates_; }

    private:
        int* starts_;
        int* updates_;
    };

} // namespace

TEST_CASE("the library reports its version")
{
    CHECK(std::string(version()) == "0.1.0");
}

TEST_CASE("the engine is created and released through the library")
{
    auto engine = makeNullEngine();
    REQUIRE(engine.get() != nullptr);
    CHECK(engine->backend() == Backend::Null);
    CHECK(engine->window() == nullptr); // headless: no window
    engine.reset();
    CHECK(engine.get() == nullptr);
}

TEST_CASE("a null title falls back to the default")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.title = nullptr;
    CHECK_NOTHROW(static_cast<void>(Engine::create(config)));
}

TEST_CASE("entities carry components and can be found by name")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const Entity player = scene.createEntity("Player");
    scene.transform(player).position = {1.0f, 2.0f, 3.0f};
    const Entity tree = scene.createEntity("Tree");

    CHECK(scene.entityCount() == 2);
    CHECK(scene.find("Player") == player);
    CHECK(scene.find("Nobody") == NullEntity);
    CHECK(std::string(scene.name(player)) == "Player");
    CHECK(scene.transform(player).position == Vec3{1.0f, 2.0f, 3.0f});

    CHECK_FALSE(scene.hasMesh(tree));
    scene.setMesh(tree, engine->assets().cube());
    CHECK(scene.hasMesh(tree));
    CHECK(scene.meshRenderer(tree).mesh == engine->assets().cube());
    CHECK_FALSE(scene.hasCamera(tree));

    int visited = 0;
    scene.forEach([&](Entity) { ++visited; });
    CHECK(visited == 2);

    scene.destroy(player);
    CHECK_FALSE(scene.exists(player));
    CHECK(scene.entityCount() == 1);
}

TEST_CASE("the fluent EntityRef helper builds entities in one expression")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const Entity entity = scene.create("Box").setMesh(engine->assets().cube(), engine->assets().checkerMaterial()).setLight();
    CHECK(scene.hasMesh(entity));
    CHECK(scene.hasLight(entity));
    CHECK(scene.meshRenderer(entity).material == engine->assets().checkerMaterial());
}

TEST_CASE("destroying the active camera clears it")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const Entity camera = scene.create("Camera").setCamera();
    scene.setActiveCamera(camera);
    CHECK(scene.activeCamera() == camera);

    scene.destroy(camera);
    CHECK(scene.activeCamera() == NullEntity);
}

TEST_CASE("a transform converts to a matrix and back, and its forward follows its rotation")
{
    const Transform original{{1.0f, -2.0f, 3.0f}, Quat::angleAxis(Angle::radians(0.7f), Vec3{1.0f, 1.0f, 0.0f}), {2.0f, 3.0f, 4.0f}};
    const Transform back = Transform::fromMatrix(original.matrix());
    CHECK(back.position.x == doctest::Approx(1.0f));
    CHECK(back.scale.z == doctest::Approx(4.0f));
    CHECK(std::abs(dot(back.rotation, original.rotation)) == doctest::Approx(1.0f));

    Transform transform;
    CHECK(transform.forward().z == doctest::Approx(-1.0f));
    transform.rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY());
    CHECK(transform.forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("the sample glTF model imports with its parts and node transforms")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    const ModelHandle model = assets.loadModel(sampleModel);
    REQUIRE(model.valid());

    REQUIRE(assets.modelPartCount(model) == 2);
    const ModelPart crate = assets.modelPart(model, 0);
    const ModelPart pyramid = assets.modelPart(model, 1);
    CHECK(std::string(crate.name) == "Crate");
    CHECK(std::string(pyramid.name) == "Pyramid");
    CHECK(crate.mesh.valid());
    CHECK(crate.transform[3].x == doctest::Approx(-1.5f));
    CHECK(pyramid.transform[3].x == doctest::Approx(1.5f));
}

TEST_CASE("instantiating a model places its parts relative to the root transform")
{
    auto engine = makeNullEngine();
    const ModelHandle model = engine->assets().loadModel(sampleModel);
    REQUIRE(model.valid());

    Transform root;
    root.position = {10.0f, 0.0f, 0.0f};
    root.scale = Vec3{2.0f};
    const std::vector<Entity> entities = engine->scene().instantiate(engine->assets(), model, root);

    REQUIRE(entities.size() == 2);
    const Transform& crate = engine->scene().transform(entities[0]);
    CHECK(crate.position.x == doctest::Approx(10.0f + 2.0f * -1.5f));
    CHECK(crate.scale.x == doctest::Approx(2.0f));
    CHECK(std::string(engine->scene().name(entities[0])) == "Crate");
    CHECK(engine->scene().hasMesh(entities[0]));
}

TEST_CASE("failures come back as return values with a message, never as exceptions")
{
    auto engine = makeNullEngine();
    const ModelHandle missing = engine->assets().loadModel("/definitely/not/there.gltf");
    CHECK_FALSE(missing.valid());
    CHECK(std::string(lastError()).find("there.gltf") != std::string::npos);

    CHECK(engine->scene().loadFile("/no/such/scene.json") < 0);
    CHECK(std::string(lastError()).find("scene.json") != std::string::npos);

    CHECK_FALSE(engine->scene().addScript(engine->scene().createEntity("A"), "Dance"));
    CHECK(std::string(lastError()).find("Dance") != std::string::npos);

    uint8_t tiny[4];
    CHECK_FALSE(engine->renderToImage({64, 64}, tiny, sizeof(tiny))); // the buffer is too small
}

TEST_CASE("the demo scene file loads with its entities, camera, light and scripts")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    CHECK(scene.loadFile(demoScene) == 5);

    CHECK(scene.transform(scene.find("Floor")).scale.x == doctest::Approx(7.0f));
    const Entity camera = scene.find("Camera");
    CHECK(scene.activeCamera() == camera);
    CHECK(scene.transform(camera).forward().y < 0.0f); // tilted down towards the scene
    CHECK(scene.hasLight(scene.find("Sun")));
    REQUIRE(scene.scriptCount(scene.find("Spinning cube")) == 1);
    CHECK(std::string(scene.scriptType(scene.find("Spinning cube"), 0)) == "Spin");
    CHECK(scene.transform(scene.find("Circling cube")).scale.x == doctest::Approx(0.4f)); // one number scales all axes
}

TEST_CASE("a scene file can place a glTF model and define a material from an image")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_scene_model.json", R"({
        "materials": [ { "name": "wood", "image": ")" LENS_RESOURCE_DIR R"(/models/checker.png" } ],
        "models": [ { "file": ")" LENS_RESOURCE_DIR R"(/models/sample.gltf", "transform": { "position": [0, 0, 5] } } ],
        "entities": [ { "name": "Box", "mesh": "cube", "material": "wood" } ]
    })");
    const long long created = engine->scene().loadFile(path.string().c_str());
    std::filesystem::remove(path);

    CHECK(created == 3); // two model parts plus the box
    CHECK(engine->assets().findMaterial("wood").valid());
    CHECK(engine->scene().transform(engine->scene().find("Pyramid")).position.z == doctest::Approx(5.0f));
}

TEST_CASE("scene file errors name the file and the problem")
{
    auto engine = makeNullEngine();
    const auto check = [&](const std::string& file, const std::string& json, const std::string& expected) {
        const auto path = writeScene(file, json);
        CHECK(engine->scene().loadFile(path.string().c_str()) < 0);
        CHECK(std::string(lastError()).find(expected) != std::string::npos);
        std::filesystem::remove(path);
    };
    check("lens_api_bad_mesh.json", R"({ "entities": [ { "name": "A", "mesh": "dragon" } ] })", "unknown mesh 'dragon'");
    check("lens_api_bad_script.json", R"({ "entities": [ { "name": "A", "scripts": [ { "type": "Dance" } ] } ] })", "Unknown script 'Dance'");
    check("lens_api_broken.json", R"({ "entities": [ )", "lens_api_broken.json");
    check("lens_api_bad_vec.json", R"({ "entities": [ { "transform": { "position": [1, 2] } } ] })", "[x, y, z]");
}

TEST_CASE("a script starts once and updates every frame")
{
    auto engine = makeNullEngine();
    int starts = 0;
    int updates = 0;
    const Entity entity = engine->scene().createEntity("Thing");
    engine->scene().addScript<Counter>(entity, &starts, &updates);

    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }
    CHECK(starts == 1);
    CHECK(updates == 3);
    CHECK(engine->frameCount() == 3);

    // A script attached later starts on its own first frame.
    engine->scene().addScript<Counter>(entity, &starts, &updates);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(starts == 2);
    CHECK(updates == 5);
}

TEST_CASE("scripts are destroyed when their entity or the engine goes away")
{
    static int alive = 0;
    struct Tracked final : Script {
        Tracked() { ++alive; }
        ~Tracked() override { --alive; }
    };

    {
        auto engine = makeNullEngine();
        const Entity a = engine->scene().createEntity("A");
        engine->scene().addScript<Tracked>(a);
        engine->scene().addScript<Tracked>(engine->scene().createEntity("B"));
        CHECK(alive == 2);
        engine->scene().destroy(a);
        CHECK(alive == 1);
    }
    CHECK(alive == 0);
}

TEST_CASE("scripts can create and remove entities, even their own, while they run")
{
    class Spawner final : public Script {
    public:
        void onUpdate(ScriptContext& context) override
        {
            context.scene.createEntity("Child");      // creating while the system iterates is fine
            context.scene.destroyLater(context.self); // and so is removing yourself, once everything ran
        }
    };

    auto engine = makeNullEngine();
    const Entity spawner = engine->scene().createEntity("Spawner");
    engine->scene().addScript<Spawner>(spawner);

    REQUIRE(engine->beginFrame());
    CHECK_FALSE(engine->scene().exists(spawner));
    CHECK(engine->scene().find("Child") != NullEntity);
    CHECK(engine->scene().entityCount() == 1);
}

TEST_CASE("a script can be registered by name and then used from code and from scene files")
{
    struct Marker final : Script {
        explicit Marker(const ScriptParams& params) : value(params.number("value", -1.0)) {}
        void onUpdate(ScriptContext& context) override { context.transform().position.x = static_cast<float>(value); }
        double value;
    };

    auto engine = makeNullEngine();
    REQUIRE(engine->registerScript<Marker>("Marker"));

    const auto path = writeScene("lens_api_marker.json", R"({ "entities": [ { "name": "M", "scripts": [ { "type": "Marker", "value": 7 } ] } ] })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);

    REQUIRE(engine->beginFrame());
    CHECK(engine->scene().transform(engine->scene().find("M")).position.x == doctest::Approx(7.0f));
}

TEST_CASE("input events sent through the sink are seen by scripts and by the user")
{
    auto engine = makeNullEngine();
    InputSink& sink = engine->inputSink();
    sink.keyEvent(Key::W, true);
    CHECK(engine->input().isDown(Key::W));
    CHECK(engine->input().wasPressed(Key::W));

    REQUIRE(engine->beginFrame());
    engine->endFrame(); // the end of the frame clears what only lasts one frame
    CHECK(engine->input().isDown(Key::W));
    CHECK_FALSE(engine->input().wasPressed(Key::W));
}

TEST_CASE("headless rendering with the null backend returns the clear colour")
{
    auto engine = makeNullEngine();
    REQUIRE(engine->scene().loadFile(demoScene) == 5);

    const std::vector<uint8_t> pixels = engine->renderToImage({64, 36});
    REQUIRE(pixels.size() == 64u * 36u * 4u);
    CHECK(pixels[0] == 5);
    CHECK(pixels[3] == 255);
}

// --- Pictures drawn by a real GPU -------------------------------------------------------------------------------

namespace {

    struct Pixel {
        int r, g, b;
    };

    Pixel pixelAt(const std::vector<uint8_t>& image, int width, int x, int y)
    {
        const size_t offset = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
        return {image[offset], image[offset + 1], image[offset + 2]};
    }

    int distance(Pixel a, Pixel b)
    {
        return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
    }

    // Draws the demo scene headlessly on Vulkan. Returns an empty image when there is no GPU.
    std::vector<uint8_t> renderDemo(double time, int width = 320, int height = 180)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        config.fixedTime = time;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        REQUIRE(engine->scene().loadFile(demoScene) == 5);
        REQUIRE(engine->beginFrame()); // runs the scripts at the fixed time
        return engine->renderToImage({width, height});
    }

} // namespace

TEST_CASE("headless Vulkan rendering draws the scene")
{
    const auto image = renderDemo(1.0);
    if (image.empty()) return;
    REQUIRE(image.size() == 320u * 180u * 4u);

    // The clear colour (0.02, 0.02, 0.05 linear) becomes about (39, 39, 63) once encoded as sRGB.
    const Pixel sky = pixelAt(image, 320, 2, 2);
    CHECK(std::abs(sky.r - 39) <= 2);
    CHECK(std::abs(sky.g - 39) <= 2);
    CHECK(std::abs(sky.b - 63) <= 2);

    CHECK(distance(pixelAt(image, 320, 160, 175), sky) > 60); // the floor
    CHECK(distance(pixelAt(image, 320, 160, 80), sky) > 60);  // the cube
}

TEST_CASE("the same time always gives the same picture, a different time a different one")
{
    const auto first = renderDemo(1.0);
    if (first.empty()) return;
    CHECK(first == renderDemo(1.0));  // rendering is deterministic
    CHECK(first != renderDemo(2.5));  // and the animation really moves things
}

TEST_CASE("the picture keeps its proportions when the image shape changes")
{
    const auto square = renderDemo(1.0, 200, 200);
    if (square.empty()) return;
    const auto wide = renderDemo(1.0, 400, 200);

    const auto sceneColumns = [](const std::vector<uint8_t>& image, int width, int height) {
        int count = 0;
        const Pixel sky = pixelAt(image, width, 1, 1);
        for (int x = 0; x < width; ++x) {
            if (distance(pixelAt(image, width, x, height - 3), sky) > 60) ++count; // a row through the floor
        }
        return count;
    };
    CHECK(sceneColumns(square, 200, 200) == 200); // the floor covers the full width in both
    CHECK(sceneColumns(wide, 400, 200) == 400);
}
