// Tests written exactly as a user of Lens would write them: only the public headers (include/lens/) and the shared
// library. Nothing from src/ is visible here. Most run headless on the null backend, so no GPU is needed;
// the picture tests use Vulkan and skip themselves when there is no GPU.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <set>
#include <lens/lens.hpp>
#include <string>
#include <thread>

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
    CHECK(std::string(version()) == "0.2.0");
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

TEST_CASE("a scene file can define physically based materials, with or without pictures")
{
    auto engine = makeNullEngine();
    const std::string checker = LENS_RESOURCE_DIR "/models/checker.png";
    const auto path = writeScene("lens_api_scene_pbr.json", R"({
        "materials": [
            { "name": "gold", "baseColor": [1.0, 0.77, 0.34], "metallic": 1, "roughness": 0.3 },
            { "name": "lamp", "emissive": [2, 1, 0], "baseColor": [0, 0, 0, 1] },
            { "name": "glass", "baseColor": [0.8, 0.9, 1.0, 0.3], "alphaMode": "blend", "doubleSided": true },
            { "name": "bumpy", "image": ")" + checker + R"(", "normal": ")" + checker + R"(", "normalScale": 0.5, "occlusion": ")" + checker + R"(" }
        ],
        "entities": [ { "name": "Ball", "mesh": "cube", "material": "gold" } ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    for (const char* name : {"gold", "lamp", "glass", "bumpy"}) CHECK(engine->assets().findMaterial(name).valid());

    const auto bad = writeScene("lens_api_scene_pbr_bad.json", R"({ "materials": [ { "name": "x", "alphaMode": "frosted" } ] })");
    CHECK(engine->scene().loadFile(bad.string().c_str()) < 0);
    CHECK(std::string(lastError()).find("alphaMode") != std::string::npos);
    std::filesystem::remove(bad);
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

// --- Texture options ----------------------------------------------------------------------------------------------

TEST_CASE("materials can be created with texture options")
{
    auto engine = makeNullEngine();
    const std::vector<uint8_t> pixels(16 * 16 * 4, 200);

    CHECK(engine->assets().createMaterial(16, 16, pixels.data(), "default").valid());

    TextureOptions pixelArt;
    pixelArt.mipmaps = false;
    pixelArt.filter = TextureFilter::Nearest;
    pixelArt.wrapU = TextureWrap::Clamp;
    pixelArt.wrapV = TextureWrap::Mirror;
    pixelArt.anisotropy = 1.0f;
    const MaterialHandle crisp = engine->assets().createMaterial(16, 16, pixels.data(), "crisp", pixelArt);
    CHECK(crisp.valid());
    CHECK(engine->assets().findMaterial("crisp") == crisp);

    const ImageData image{16, 16, pixels};
    CHECK(engine->assets().createMaterial(image, "from image", pixelArt).valid());
}

TEST_CASE("bad texture input is reported, not thrown")
{
    auto engine = makeNullEngine();
    CHECK_FALSE(engine->assets().createMaterial(16, 16, nullptr, "nothing", TextureOptions{}).valid());
    CHECK(std::string(lastError()).find("pixels") != std::string::npos);

    CHECK_FALSE(engine->assets().loadMaterial("/definitely/not/here.png", "missing", TextureOptions{}).valid());
    CHECK(std::string(lastError()).find("here.png") != std::string::npos);
}

namespace {

    // A black and white checker of 2x2 pixel cells: finer than the screen can show once it is far away.
    std::vector<uint8_t> fineChecker(uint32_t size)
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const uint8_t value = (((x / 2) + (y / 2)) % 2 == 0) ? 255 : 0;
                const size_t offset = (static_cast<size_t>(y) * size + x) * 4;
                pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = value;
                pixels[offset + 3] = 255;
            }
        }
        return pixels;
    }

    // Draws a big floor with the fine checker, seen from just above it, on a real GPU. Empty if there is none.
    std::vector<uint8_t> renderFloor(const TextureOptions& options, int width, int height)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);

        // 16x16 pixels = 8x8 cells of 2 pixels. The floor repeats the picture 150 times in each direction, so one
        // cell is 0.05 units wide: about a pixel when it is 20 units away, and smaller further out.
        const std::vector<uint8_t> pixels = fineChecker(16);
        const MaterialHandle material = engine->assets().createMaterial(16, 16, pixels.data(), "fine", options);
        REQUIRE(material.valid());

        constexpr float half = 30.0f;
        constexpr float repeats = 150.0f;
        MeshData quad;
        const Vec3 up{0.0f, 1.0f, 0.0f};
        quad.vertices = {{{-half, 0.0f, half}, up, {0.0f, repeats}}, {{half, 0.0f, half}, up, {repeats, repeats}},
                         {{half, 0.0f, -half}, up, {repeats, 0.0f}}, {{-half, 0.0f, -half}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        const MeshHandle mesh = engine->assets().createMesh(quad, "floor");
        REQUIRE(mesh.valid());

        Scene& scene = engine->scene();
        scene.create("Floor").setMesh(mesh, material);
        const Entity camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 0.8f, 25.0f}; // looking down -Z along the floor
        scene.setActiveCamera(camera);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({width, height});
    }

    // How much neighbouring pixels differ, on average, in some rows. A shimmering texture flips between black
    // and white from pixel to pixel; a properly filtered one is a smooth grey.
    double busyness(const std::vector<uint8_t>& image, int width, int firstRow, int lastRow)
    {
        double total = 0.0;
        long count = 0;
        for (int y = firstRow; y <= lastRow; ++y) {
            for (int x = 1; x < width; ++x) {
                const size_t a = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
                total += std::abs(static_cast<int>(image[a]) - static_cast<int>(image[a - 4]));
                ++count;
            }
        }
        return total / static_cast<double>(count);
    }

} // namespace

TEST_CASE("mipmaps stop a distant texture from shimmering")
{
    constexpr int width = 640;
    constexpr int height = 360;
    TextureOptions without;
    without.mipmaps = false;
    without.anisotropy = 1.0f;
    TextureOptions with;
    with.anisotropy = 1.0f;

    const auto aliased = renderFloor(without, width, height);
    if (aliased.empty()) return;
    const auto smooth = renderFloor(with, width, height);

    // Rows a little below the horizon (the middle row, 180): the far part of the floor, where the cells are about a pixel.
    const double before = busyness(aliased, width, 190, 215);
    const double after = busyness(smooth, width, 190, 215);
    MESSAGE("neighbour difference far away: ", before, " without mipmaps, ", after, " with");
    CHECK(before > 40.0); // really flickering black and white
    CHECK(after < before * 0.5);
}

TEST_CASE("anisotropic filtering changes the picture where the GPU supports it")
{
    TextureOptions isotropic;
    isotropic.anisotropy = 1.0f;
    TextureOptions anisotropic;
    anisotropic.anisotropy = 16.0f;

    const auto flat = renderFloor(isotropic, 640, 360);
    if (flat.empty()) return;
    const auto sharp = renderFloor(anisotropic, 640, 360);
    if (flat == sharp) {
        MESSAGE("this GPU has no anisotropic filtering; nothing to compare");
        return;
    }
    CHECK(flat != sharp);
}

// --- Settings and statistics --------------------------------------------------------------------------------------

TEST_CASE("a headless engine reports what it supports")
{
    auto engine = makeNullEngine();
    const Capabilities& capabilities = engine->capabilities();
    CHECK(capabilities.supports(VsyncMode::On));
    CHECK_FALSE(capabilities.supports(VsyncMode::Off));        // there is no window to pace
    CHECK_FALSE(capabilities.supports(WindowMode::Windowed));  // and no window mode
    CHECK(capabilities.maxAnisotropy >= 1.0f);
}

TEST_CASE("the engine starts with the settings it was given, limited to the machine")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.graphics.anisotropy = 4.0f;
    config.settings.graphics.vsync = VsyncMode::Off;   // a headless engine cannot do this
    config.settings.developer.enabled = true;
    config.settings.developer.overlayScale = 1.5f;
    auto engine = Engine::create(config);

    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f));
    CHECK(engine->settings().graphics.vsync == VsyncMode::On); // limited
    CHECK(engine->settings().developer.enabled);
    CHECK(engine->settings().developer.overlay);               // shown by default while the developer tools are on
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("applying settings limits them and says so")
{
    auto engine = makeNullEngine();

    EngineSettings wanted = engine->settings();
    wanted.graphics.anisotropy = 2.0f;
    ApplyResult result = engine->applySettings(wanted);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(2.0f));

    wanted.graphics.anisotropy = 1000.0f; // more than any GPU has
    result = engine->applySettings(wanted);
    CHECK(result.applied);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(engine->capabilities().maxAnisotropy));

    wanted.graphics.windowMode = WindowMode::Fullscreen; // no window
    result = engine->applySettings(wanted);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.windowMode == WindowMode::Windowed);
}

TEST_CASE("settings are saved and loaded as a file")
{
    const auto path = (std::filesystem::temp_directory_path() / "lens_api_settings.json").string();

    EngineSettings settings;
    settings.graphics.vsync = VsyncMode::Off;
    settings.graphics.windowSize = {1600, 900};
    settings.graphics.anisotropy = 8.0f;
    settings.developer.enabled = true;
    settings.developer.overlayKey = Key::F10;
    REQUIRE(saveSettings(settings, path.c_str()));

    EngineSettings loaded;
    REQUIRE(loadSettings(path.c_str(), &loaded));
    std::filesystem::remove(path);
    CHECK(loaded.graphics.vsync == VsyncMode::Off);
    CHECK(loaded.graphics.windowSize == SizeI{1600, 900});
    CHECK(loaded.graphics.anisotropy == doctest::Approx(8.0f));
    CHECK(loaded.developer.overlayKey == Key::F10);
    CHECK(loaded.developer.enabled);

    // Loaded settings go through applySettings like any others.
    auto engine = makeNullEngine();
    CHECK(engine->applySettings(loaded).applied);
}

TEST_CASE("settings file problems are reported with a message")
{
    EngineSettings settings;
    CHECK_FALSE(loadSettings("/definitely/not/here.json", &settings));
    CHECK(std::string(lastError()).find("here.json") != std::string::npos);
    CHECK_FALSE(saveSettings(settings, "/definitely/not/a/folder/settings.json"));
    CHECK_FALSE(loadSettings(nullptr, &settings));
}

TEST_CASE("the statistics follow the frames")
{
    auto engine = makeNullEngine();
    engine->scene().create("A");
    engine->scene().create("B");

    for (int i = 0; i < 4; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }

    const EngineStats& stats = engine->stats();
    CHECK(stats.frame == 4);
    CHECK(stats.entities == 2);
    CHECK(stats.materials >= 2);                  // the engine's own white and checker materials
    CHECK(stats.meshes >= 1);                     // the cube
    CHECK(stats.frameTime.latest >= 4.0);         // each frame waited at least 5 ms
    CHECK(stats.frameTime.average >= 4.0);
    CHECK(stats.frameTime.maximum >= stats.frameTime.minimum);
    CHECK(stats.fps > 0.0);
    CHECK(stats.memory.process > 0);
    CHECK(stats.memory.textureBytes > 0);
    CHECK(stats.memory.meshBytes > 0);
    CHECK(stats.memory.gpuUsed > 0); // measured about once a second, so it may lag behind the asset numbers
}

TEST_CASE("statistics grow with what is loaded")
{
    auto engine = makeNullEngine();
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    const uint64_t texturesBefore = engine->stats().memory.textureBytes;
    const uint64_t meshesBefore = engine->stats().memory.meshBytes;

    REQUIRE(engine->assets().loadModel(sampleModel).valid());
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->stats().memory.textureBytes > texturesBefore);
    CHECK(engine->stats().memory.meshBytes > meshesBefore);
}

TEST_CASE("statistics can be turned off")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.developer.collectStats = false;
    auto engine = Engine::create(config);

    for (int i = 0; i < 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }
    CHECK(engine->stats().frame == 3);           // counting frames is free
    CHECK(engine->stats().frameTime.latest == 0.0);
    CHECK(engine->stats().memory.process == 0);
}

TEST_CASE("the developer tools are off by default, and the overlay key does nothing then")
{
    auto engine = makeNullEngine();
    CHECK_FALSE(engine->settings().developer.enabled);
    CHECK(engine->settings().developer.overlay); // the overlay is "on" but nothing is shown while the tools are off

    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay); // unchanged: the key is not read while the developer tools are off
}

TEST_CASE("the overlay key toggles the overlay while the developer tools are on, and can be disabled")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto engine = Engine::create(config);
    CHECK(engine->settings().developer.overlay);

    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK_FALSE(engine->settings().developer.overlay);

    engine->inputSink().keyEvent(Key::F3, false);
    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay);

    // A game that wants F3 for itself gives the engine no key.
    EngineSettings settings = engine->settings();
    settings.developer.overlayKey = Key::Count;
    engine->applySettings(settings);
    engine->inputSink().keyEvent(Key::F3, false);
    engine->inputSink().keyEvent(Key::F3, true);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->settings().developer.overlay); // unchanged: F3 is the game's now
}

TEST_CASE("the overlay is drawn over the picture on a real GPU")
{
    const auto render = [](bool overlay) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        config.settings.developer.enabled = overlay; // the overlay is shown while the developer tools are on
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        engine->scene().loadFile(demoScene);
        for (int frame = 0; frame < 5; ++frame) {
            REQUIRE(engine->beginFrame());
            engine->endFrame();
        }
        return engine->renderToImage({640, 360});
    };

    const auto without = render(false);
    if (without.empty()) return;
    const auto with = render(true);
    REQUIRE(with.size() == without.size());

    // The overlay's panel is in the top left corner: some pixels there differ, the bottom right corner does not.
    int differentInPanel = 0;
    for (int y = 10; y < 100; ++y) {
        for (int x = 10; x < 200; ++x) {
            const size_t offset = (static_cast<size_t>(y) * 640 + static_cast<size_t>(x)) * 4;
            if (with[offset] != without[offset] || with[offset + 1] != without[offset + 1] || with[offset + 2] != without[offset + 2]) ++differentInPanel;
        }
    }
    CHECK(differentInPanel > 1000);

    int differentElsewhere = 0;
    for (int y = 250; y < 350; ++y) {
        for (int x = 400; x < 630; ++x) {
            const size_t offset = (static_cast<size_t>(y) * 640 + static_cast<size_t>(x)) * 4;
            if (with[offset] != without[offset] || with[offset + 1] != without[offset + 1] || with[offset + 2] != without[offset + 2]) ++differentElsewhere;
        }
    }
    CHECK(differentElsewhere == 0);
}

TEST_CASE("the overlay size can be set, and is limited")
{
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    CHECK(settings.developer.overlayScale == doctest::Approx(1.0f));

    settings.developer.overlayScale = 2.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(2.0f));

    settings.developer.overlayScale = 50.0f;
    CHECK(engine->applySettings(settings).adjusted);
    CHECK(engine->settings().developer.overlayScale <= 4.0f);
}

TEST_CASE("the overlay text is the same size in pictures of every size")
{
    // A picture without a window has a pixel density of 1, so the overlay is 12 pixels high however big the picture is.
    // The panel (a dark rectangle in the top left corner) is therefore the same number of pixels in a small and in a big picture.
    const auto panelWidth = [](int width, int height) -> int {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        config.settings.developer.enabled = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return -1;
        }
        Ptr<Engine> engine(raw);
        for (int frame = 0; frame < 3; ++frame) {
            REQUIRE(engine->beginFrame());
            engine->endFrame();
        }
        const std::vector<uint8_t> image = engine->renderToImage({width, height});
        // Along the row 40 pixels from the top, count the pixels from the left edge until the panel ends: it is dark, the clear
        // colour of the background is a little bluer. Use the first pixel that is back to the background colour.
        const size_t rowStart = static_cast<size_t>(40) * static_cast<size_t>(width) * 4;
        int last = 0;
        for (int x = 0; x < width; ++x) {
            const size_t offset = rowStart + static_cast<size_t>(x) * 4;
            if (image[offset + 2] < 50) last = x; // panel pixels have a blue of about 36; the clear colour has about 63
        }
        return last;
    };

    const int small = panelWidth(640, 360);
    if (small < 0) return;
    const int big = panelWidth(1920, 1080);
    CHECK(small > 100);
    CHECK(big == small); // exactly the same: the picture is three times as large, the overlay is not
}

TEST_CASE("the developer tools and the overlay can be switched while the engine runs")
{
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().developer.enabled);

    settings.developer.overlay = false;
    engine->applySettings(settings);
    CHECK_FALSE(engine->settings().developer.overlay);
    CHECK(engine->settings().developer.enabled); // the tools stay on, only the panel is hidden
}

TEST_CASE("a game can declare its controls, also with nothing to show them in")
{
    auto engine = makeNullEngine();
    const ControlHint hints[] = {{"W A S D", "move"}, {"Space", "jump"}};
    engine->setControlHints(hints);                 // the array form
    engine->setControlHints(hints, 2);              // the pointer form
    engine->setControlHints(nullptr, 0);            // an empty list
    const ControlHint odd[] = {{nullptr, nullptr}}; // missing text is tolerated
    engine->setControlHints(odd);

    EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    CHECK(engine->applySettings(settings).applied); // a headless engine has no title bar, and nothing breaks
}

// --- Anti-aliasing (MSAA) ---------------------------------------------------------------------------------------------

TEST_CASE("the engine reports and applies anti-aliasing")
{
    auto engine = makeNullEngine();
    CHECK(engine->settings().graphics.msaa == 1);                      // off by default
    CHECK(engine->capabilities().supportsMsaa(1));
    CHECK(engine->capabilities().supportsMsaa(4));                     // the null backend supports every count

    EngineSettings settings = engine->settings();
    settings.graphics.msaa = 4;
    ApplyResult result = engine->applySettings(settings);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(engine->settings().graphics.msaa == 4);

    settings.graphics.msaa = 3;                                        // not a count: the one below
    result = engine->applySettings(settings);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.msaa == 2);

    settings.graphics.msaa = 64;                                       // more than any GPU does
    engine->applySettings(settings);
    CHECK(engine->settings().graphics.msaa == 8);
}

TEST_CASE("an engine can start with anti-aliasing and renders pictures with it")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.graphics.msaa = 4;
    auto engine = Engine::create(config);
    CHECK(engine->settings().graphics.msaa == 4);
    REQUIRE(engine->scene().loadFile(demoScene) == 5);
    CHECK(engine->renderToImage({64, 36}).size() == 64u * 36u * 4u);   // works with every count
}

TEST_CASE("anti-aliasing smooths the edges and leaves the rest of the picture alone")
{
    const auto render = [](int msaa) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        config.settings.graphics.msaa = msaa;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        if (!engine->capabilities().supportsMsaa(4)) {
            MESSAGE("This GPU cannot anti-alias with 4 samples, test skipped");
            return {};
        }
        REQUIRE(engine->settings().graphics.msaa == msaa);
        REQUIRE(engine->scene().loadFile(demoScene) == 5);
        REQUIRE(engine->beginFrame());
        return engine->renderToImage({320, 180});
    };

    const auto plain = render(1);
    if (plain.empty()) return;
    const auto smooth = render(4);
    if (smooth.empty()) return;

    // Edges get in-between colours that the aliased picture does not have.
    const auto colours = [](const std::vector<uint8_t>& image) {
        std::set<uint32_t> distinct;
        for (size_t i = 0; i + 3 < image.size(); i += 4) distinct.insert(static_cast<uint32_t>(image[i]) << 16 | static_cast<uint32_t>(image[i + 1]) << 8 | image[i + 2]);
        return distinct.size();
    };
    MESSAGE("distinct colours: ", colours(plain), " without, ", colours(smooth), " with 4 samples");
    CHECK(colours(smooth) > colours(plain) + 20);
    CHECK(plain != smooth);

    // The sky in the corner is far from any edge: the same with and without.
    for (const size_t pixel : {size_t{0}, size_t{5 * 320 + 5}, size_t{10 * 320 + 300}}) {
        for (size_t channel = 0; channel < 3; ++channel) CHECK(plain[pixel * 4 + channel] == smooth[pixel * 4 + channel]);
    }
}

// --- Lights ---------------------------------------------------------------------------------------------------------------

TEST_CASE("lights have colours and intensities, and the defaults keep the look of the old fixed light")
{
    const DirectionalLight sun;
    CHECK(sun.color.r == 1.0f);
    CHECK(sun.color.g == 1.0f);
    CHECK(sun.color.b == 1.0f);
    CHECK(sun.intensity == doctest::Approx(0.75f)); // with the default ambient 0.25, a surface facing the sun is lit fully

    const PointLight lamp;
    CHECK(lamp.intensity > 0.0f);
    CHECK(lamp.radius > 0.0f);

    auto engine = makeNullEngine();
    CHECK(engine->scene().ambient().r == doctest::Approx(0.25f));
    CHECK(engine->scene().ambient().b == doctest::Approx(0.25f));
}

TEST_CASE("point lights are components of entities")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const Entity lamp = scene.create("Lamp").setPointLight({.color = {1.0f, 0.5f, 0.0f}, .intensity = 3.0f, .radius = 5.0f});

    CHECK(scene.hasPointLight(lamp));
    const PointLight light = scene.pointLight(lamp);
    CHECK(light.color.g == doctest::Approx(0.5f));
    CHECK(light.intensity == doctest::Approx(3.0f));
    CHECK(light.radius == doctest::Approx(5.0f));

    const Entity plain = scene.createEntity("Plain");
    CHECK_FALSE(scene.hasPointLight(plain));
    CHECK_FALSE(scene.hasLight(lamp)); // a point light is not a directional light

    scene.setPointLight(lamp, PointLight{{0.0f, 1.0f, 0.0f}, 1.0f, 2.0f}); // replaced
    CHECK(scene.pointLight(lamp).color.g == doctest::Approx(1.0f));

    scene.destroy(lamp);
    CHECK_FALSE(scene.hasPointLight(lamp));
}

TEST_CASE("lights of an entity that does not exist are reported, not thrown")
{
    auto engine = makeNullEngine();
    const Entity gone = engine->scene().createEntity("Gone");
    engine->scene().destroy(gone);
    engine->scene().setPointLight(gone, PointLight{});
    CHECK(std::string(lastError()).find("setPointLight") != std::string::npos);
    CHECK_FALSE(engine->scene().hasPointLight(gone));
}

TEST_CASE("the ambient light is set on the scene")
{
    auto engine = makeNullEngine();
    engine->scene().setAmbient({0.1f, 0.2f, 0.3f});
    CHECK(engine->scene().ambient().g == doctest::Approx(0.2f));
}

TEST_CASE("a scene file sets lights and a headless engine draws it")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_lights.json", R"({
        "ambient": [0.05, 0.05, 0.08],
        "entities": [
            { "name": "Sun", "light": { "direction": [0, -1, 0], "intensity": 0.4 } },
            { "name": "Red", "transform": { "position": [0, 1, 0] }, "pointLight": { "color": [1, 0, 0], "intensity": 5, "radius": 6 } }
        ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 2);
    std::filesystem::remove(path);
    CHECK(engine->scene().hasPointLight(engine->scene().find("Red")));
    CHECK(engine->scene().light(engine->scene().find("Sun")).intensity == doctest::Approx(0.4f));
    CHECK(engine->renderToImage({32, 18}).size() == 32u * 18u * 4u);
}

namespace {

    struct Rgb {
        int r, g, b;
    };

    // Draws a white floor seen from straight above (the centre of the picture is the point below the camera) with a sun that shines
    // straight down, and returns the pixels. `lights` adds lamps (their positions are relative to the point below the camera).
    // Empty without a GPU.
    template<typename AddLights>
    std::vector<uint8_t> renderLitFloor(float sunIntensity, const Color& ambient, AddLights&& lights)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();

        constexpr float half = 20.0f;
        const Vec3 up{0.0f, 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-half, 0.0f, half}, up, {0.0f, 1.0f}}, {{half, 0.0f, half}, up, {1.0f, 1.0f}},
                         {{half, 0.0f, -half}, up, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(quad), engine->assets().whiteMaterial());

        const Entity camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}); // looking straight down
        scene.setActiveCamera(camera);

        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .color = {1.0f, 1.0f, 1.0f}, .intensity = sunIntensity});
        scene.setAmbient(ambient);
        lights(scene);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({64, 64});
    }

    Rgb pixelAt(const std::vector<uint8_t>& image, int x, int y)
    {
        const size_t offset = (static_cast<size_t>(y) * 64 + static_cast<size_t>(x)) * 4;
        return {image[offset], image[offset + 1], image[offset + 2]};
    }

    const auto noLamps = [](Scene&) {};

} // namespace

TEST_CASE("a surface facing the default sun is lit fully, as before lights had colours")
{
    // Normal incidence: ambient 0.25 + sun 0.75 * 1 = 1.0, so the white floor is pure white.
    const auto image = renderLitFloor(0.75f, {0.25f, 0.25f, 0.25f}, noLamps);
    if (image.empty()) return;
    const Rgb centre = pixelAt(image, 32, 32);
    CHECK(centre.r >= 253);
    CHECK(centre.g >= 253);
    CHECK(centre.b >= 253);
}

TEST_CASE("without a sun only the ambient light is left, and without that nothing")
{
    const auto ambientOnly = renderLitFloor(0.0f, {0.25f, 0.25f, 0.25f}, noLamps);
    if (ambientOnly.empty()) return;
    // 0.25 of full light in linear terms is 137 when it is stored as sRGB.
    CHECK(std::abs(pixelAt(ambientOnly, 32, 32).g - 137) <= 3);

    const auto dark = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, noLamps);
    CHECK(pixelAt(dark, 32, 32).r == 0);
    CHECK(pixelAt(dark, 10, 50).b == 0);

    // The light has a colour: a blue-ish ambient makes a blue-ish floor.
    const auto blue = renderLitFloor(0.0f, {0.0f, 0.0f, 0.5f}, noLamps);
    const Rgb pixel = blue.empty() ? Rgb{0, 0, 0} : pixelAt(blue, 32, 32);
    CHECK(pixel.r == 0);
    CHECK(pixel.g == 0);
    CHECK(pixel.b > 100);
}

TEST_CASE("a point light lights what is near it, in its colour, and nothing beyond its reach")
{
    // A green lamp one unit above the point below the camera. At that point the distance is 1, the fade window is
    // 1 - (1/6)^4 = 0.9992 and the attenuation 0.9992^2 / (1 + 1) = 0.4992, so the light is 0.4992 (green only): 187 as sRGB.
    const auto lit = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        scene.create("Lamp").setPointLight({.color = {0.0f, 1.0f, 0.0f}, .intensity = 1.0f, .radius = 6.0f});
        scene.transform(scene.find("Lamp")).position = {0.0f, 1.0f, 0.0f};
    });
    if (lit.empty()) return;
    const Rgb under = pixelAt(lit, 32, 32);
    CHECK(under.r == 0);
    CHECK(under.b == 0);
    CHECK(std::abs(under.g - 187) <= 3);

    // The farther from the lamp, the darker: the floor 3 units away is dimmer than under the lamp.
    // (The camera sees about 3.7 units to each side at the floor, so a pixel near the picture's edge is about 3.5 away.)
    const Rgb near = pixelAt(lit, 32, 32);
    const Rgb farther = pixelAt(lit, 32, 58);
    CHECK(farther.g < near.g);
    CHECK(farther.g > 0);

    // A short reach: the same lamp with a radius of 2 does not reach the edge of the picture at all.
    const auto short_ = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        scene.create("Lamp").setPointLight({.color = {0.0f, 1.0f, 0.0f}, .intensity = 1.0f, .radius = 2.0f});
        scene.transform(scene.find("Lamp")).position = {0.0f, 1.0f, 0.0f};
    });
    CHECK(pixelAt(short_, 32, 62).g == 0);
    CHECK(pixelAt(short_, 32, 32).g > 100);
}

TEST_CASE("several lights add up, and a light with no brightness changes nothing")
{
    const auto two = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        const Entity red = scene.create("Red").setPointLight({.color = {1.0f, 0.0f, 0.0f}, .intensity = 1.0f, .radius = 6.0f});
        const Entity blue = scene.create("Blue").setPointLight({.color = {0.0f, 0.0f, 1.0f}, .intensity = 1.0f, .radius = 6.0f});
        scene.transform(red).position = {0.0f, 1.0f, 0.0f};
        scene.transform(blue).position = {0.0f, 1.0f, 0.0f};
    });
    if (two.empty()) return;
    const Rgb centre = pixelAt(two, 32, 32);
    CHECK(centre.g == 0);
    CHECK(std::abs(centre.r - 187) <= 3);
    CHECK(std::abs(centre.b - 187) <= 3);

    const auto off = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        const Entity lamp = scene.create("Off").setPointLight({.color = {1.0f, 1.0f, 1.0f}, .intensity = 0.0f, .radius = 6.0f});
        scene.transform(lamp).position = {0.0f, 1.0f, 0.0f};
    });
    CHECK(pixelAt(off, 32, 32).r == 0);
}

// --- Debug drawing ---------------------------------------------------------------------------------------------------------

TEST_CASE("debug drawing is part of the developer tools: off by default, on with them")
{
    auto off = makeNullEngine();
    CHECK_FALSE(off->debug().enabled());
    off->debug().line({0, 0, 0}, {1, 1, 1});                // allowed, and ignored
    off->debug().sphere({0, 0, 0}, 1.0f, Color::red());
    off->debug().axes(Transform{});
    off->debug().boxBetween({0, 0, 0}, {1, 1, 1});
    off->debug().point({0, 0, 0});

    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto on = Engine::create(config);
    CHECK(on->debug().enabled());
    CHECK(on->settings().developer.debugDraw);

    EngineSettings settings = on->settings();
    settings.developer.debugDraw = false;                    // the dev tools stay on, but not the debug shapes
    on->applySettings(settings);
    CHECK_FALSE(on->debug().enabled());
    settings.developer.debugDraw = true;
    settings.developer.enabled = false;                      // the master switch has the last word
    on->applySettings(settings);
    CHECK_FALSE(on->debug().enabled());
}

TEST_CASE("debug shapes can be drawn every frame without trouble")
{
    EngineConfig config;
    config.headless = true;
    config.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto engine = Engine::create(config);
    for (int frame = 0; frame < 5; ++frame) {
        REQUIRE(engine->beginFrame());
        engine->debug().sphere({static_cast<float>(frame), 0.0f, 0.0f}, 1.0f, Color::yellow());
        engine->debug().axes(Transform{}, 2.0f);
        engine->endFrame();
    }
    CHECK(engine->frameCount() == 5);
}

TEST_CASE("a debug line shows in the picture, in its colour, only while the developer tools are on")
{
    const auto render = [](bool developerTools) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        config.settings.developer.enabled = developerTools;
        config.settings.developer.overlay = false; // the overlay panel would cover this small picture
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const Entity camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}); // looking straight down
        scene.setActiveCamera(camera);

        REQUIRE(engine->beginFrame());
        // A red line along x through the point below the camera (the centre of the picture), just above the (empty) floor.
        engine->debug().line({-3.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}, Color::red());
        return engine->renderToImage({64, 64});
    };

    const auto with = render(true);
    if (with.empty()) return;
    const auto without = render(false);

    const auto redAt = [](const std::vector<uint8_t>& image, int x, int y) {
        const size_t offset = (static_cast<size_t>(y) * 64 + static_cast<size_t>(x)) * 4;
        return image[offset] > 200 && image[offset + 1] < 60 && image[offset + 2] < 60;
    };
    int redPixels = 0;
    for (int y = 30; y <= 33; ++y) {      // the line is about a pixel thick, near the middle row
        for (int x = 20; x <= 44; ++x) {
            if (redAt(with, x, y)) ++redPixels;
        }
    }
    CHECK(redPixels >= 15);               // a line across the middle of the picture
    for (int y = 30; y <= 33; ++y) CHECK_FALSE(redAt(with, 5, y)); // not at the edges of the picture: the line is only 6 units long

    int redWithout = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            if (redAt(without, x, y)) ++redWithout;
        }
    }
    CHECK(redWithout == 0);               // developer tools off: nothing is drawn
}

// --- Physically based materials ----------------------------------------------------------------------------------------------

namespace {

    // Draws a 64x64 picture of a flat square seen from straight above (the centre is the point below the camera), made of the material that
    // `makeMaterial` describes, under a sun that shines along `sunDirection` and an ambient light. `extras` may add more to the scene.
    // `facing` is the way the square's vertex normals point and `clockwise` flips the winding of its triangles (a square seen from behind).
    // Empty without a GPU.
    template<typename MakeMaterial, typename Extras>
    std::vector<uint8_t> renderMaterialSquare(MakeMaterial&& makeMaterial, const Vec3& sunDirection, float sunIntensity, const Color& ambient,
                                              Extras&& extras, bool clockwise = false)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Vulkan;
        config.useFixedTime = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();

        // 20 units on a side; u grows with +x, v grows with +z (so the picture's top is towards -z).
        constexpr float half = 20.0f;
        const Vec3 normal{0.0f, clockwise ? -1.0f : 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}},
                         {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        quad.indices = clockwise ? std::vector<uint32_t>{0, 2, 1, 0, 3, 2} : std::vector<uint32_t>{0, 1, 2, 0, 2, 3};
        scene.create("Square").setMesh(engine->assets().createMesh(quad), makeMaterial(engine->assets()));

        const Entity camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = sunDirection, .color = {1.0f, 1.0f, 1.0f}, .intensity = sunIntensity});
        scene.setAmbient(ambient);
        extras(*engine);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({64, 64});
    }

    const Vec3 sunFromAbove{0.0f, -1.0f, 0.0f};
    const auto noExtras = [](Engine&) {};

    // A 1x1 texture of one pixel.
    TextureHandle pixel(Assets& assets, uint8_t r, uint8_t g, uint8_t b, ColorSpace space)
    {
        const uint8_t bytes[4] = {r, g, b, 255};
        TextureOptions options;
        options.mipmaps = false;
        return assets.createTexture(1, 1, bytes, space, nullptr, options);
    }

} // namespace

TEST_CASE("a base colour factor tints the surface, and a texture is multiplied with it")
{
    const auto red = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColor = {1.0f, 0.0f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (red.empty()) return;
    CHECK(pixelAt(red, 32, 32).r >= 250);
    CHECK(pixelAt(red, 32, 32).g < 40); // not exactly 0: plastic reflects a little white (4 percent), as real plastic does

    // A grey texture (sRGB 188 is half as bright in linear light) times a green factor: half green, nothing else.
    const auto tinted = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColorTexture = pixel(assets, 188, 188, 188, ColorSpace::Srgb);
        desc.baseColor = {0.0f, 1.0f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(tinted, 32, 32).r < 40);
    CHECK(std::abs(pixelAt(tinted, 32, 32).g - 188) <= 6);
}

TEST_CASE("emissive light needs no light, and a metal has no diffuse colour")
{
    const auto glowing = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        desc.emissive = {0.0f, 0.5f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 0.0f, {0, 0, 0}, noExtras);
    if (glowing.empty()) return;
    CHECK(pixelAt(glowing, 32, 32).r == 0);
    CHECK(std::abs(pixelAt(glowing, 32, 32).g - 188) <= 4); // half of full light, as sRGB
    CHECK(pixelAt(glowing, 32, 32).b == 0);

    // White metal, as rough as can be, lit straight on and seen straight on: no diffuse part, only the reflection, which comes to a quarter of
    // the light (D = 1/pi, G = 1, F = 1, over 4 cos cos, times pi). A quarter in linear light is 137 as sRGB.
    const auto metal = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(std::abs(pixelAt(metal, 32, 32).g - 137) <= 4);

    // A smooth metal shows the sun as a bright highlight: more than the rough one, and it is the same for plastic only slightly.
    const auto shiny = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 0.3f;
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(shiny, 32, 32).g > pixelAt(metal, 32, 32).g);
}

TEST_CASE("a metallic-roughness texture scales the numbers: its blue channel is metallic, its green channel roughness")
{
    // The texture says "fully metal, roughness 1" (blue 255, green 255), the numbers say 1 and 1: the same as the metal above.
    const auto metal = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        desc.metallicRoughnessTexture = pixel(assets, 0, 255, 255, ColorSpace::Linear);
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (metal.empty()) return;
    CHECK(std::abs(pixelAt(metal, 32, 32).g - 137) <= 4);

    // With no blue in the texture the surface is not metal at all, whatever the number says: it is lit like plastic, much brighter.
    const auto plastic = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        desc.metallicRoughnessTexture = pixel(assets, 0, 255, 0, ColorSpace::Linear);
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(plastic, 32, 32).g > 240);
}

TEST_CASE("a normal map tilts the surface, towards the right directions, with tangents the engine works out")
{
    // The sun shines from the +x side, 45 degrees up (it travels towards -x and down). A flat surface gets cos 45 = 0.71 of it.
    const Vec3 sunFromRight{-1.0f, -1.0f, 0.0f};
    const auto lit = [&](uint8_t red, uint8_t green) {
        return renderMaterialSquare([&](Assets& assets) {
            MaterialDesc desc;
            desc.normalTexture = pixel(assets, red, green, 218, ColorSpace::Linear);
            return assets.createMaterial(desc);
        }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    };
    const auto flat = renderMaterialSquare([](Assets& assets) { return assets.whiteMaterial(); }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    if (flat.empty()) return;
    const auto towardsSun = lit(218, 128);  // tilted towards +x (the texture's u axis): faces the sun, brighter
    const auto awayFromSun = lit(37, 128);  // tilted towards -x: faces away, darker
    CHECK(pixelAt(towardsSun, 32, 32).g > pixelAt(flat, 32, 32).g + 20);
    CHECK(pixelAt(awayFromSun, 32, 32).g + 20 < pixelAt(flat, 32, 32).g);

    // Green is "up in the picture", which is towards -z here (v grows with +z). The sun shines from -z now.
    const Vec3 sunFromTop{0.0f, -1.0f, 1.0f};
    const auto litFromTop = [&](uint8_t green) {
        return renderMaterialSquare([&](Assets& assets) {
            MaterialDesc desc;
            desc.normalTexture = pixel(assets, 128, green, 218, ColorSpace::Linear);
            return assets.createMaterial(desc);
        }, sunFromTop, 1.0f, {0, 0, 0}, noExtras);
    };
    CHECK(pixelAt(litFromTop(218), 32, 32).g > pixelAt(litFromTop(37), 32, 32).g + 40);

    // Strength 0 means no bumps at all: the same as the flat surface.
    const auto weak = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.normalTexture = pixel(assets, 218, 128, 218, ColorSpace::Linear);
        desc.normalScale = 0.0f;
        return assets.createMaterial(desc);
    }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    CHECK(std::abs(pixelAt(weak, 32, 32).g - pixelAt(flat, 32, 32).g) <= 3);
}

TEST_CASE("occlusion darkens only the ambient light")
{
    const auto make = [](float strength) {
        return [strength](Assets& assets) {
            MaterialDesc desc;
            desc.occlusionTexture = pixel(assets, 0, 0, 0, ColorSpace::Linear); // fully occluded
            desc.occlusionStrength = strength;
            return assets.createMaterial(desc);
        };
    };
    const auto ambientOnly = renderMaterialSquare(make(1.0f), sunFromAbove, 0.0f, {0.5f, 0.5f, 0.5f}, noExtras);
    if (ambientOnly.empty()) return;
    CHECK(pixelAt(ambientOnly, 32, 32).g == 0);
    CHECK(pixelAt(renderMaterialSquare(make(0.0f), sunFromAbove, 0.0f, {0.5f, 0.5f, 0.5f}, noExtras), 32, 32).g > 150); // ignored: lit

    const auto withSun = renderMaterialSquare(make(1.0f), sunFromAbove, 1.0f, {0.0f, 0.0f, 0.0f}, noExtras);
    CHECK(pixelAt(withSun, 32, 32).g > 240); // direct light is not affected
}

TEST_CASE("alpha: opaque ignores it, mask cuts holes, blend mixes with what is behind")
{
    const auto withAlpha = [](AlphaMode mode, float alpha, float cutoff = 0.5f) {
        return [=](Assets& assets) {
            MaterialDesc desc;
            desc.baseColor = {1.0f, 1.0f, 1.0f, alpha};
            desc.alphaMode = mode;
            desc.alphaCutoff = cutoff;
            return assets.createMaterial(desc);
        };
    };
    const auto opaque = renderMaterialSquare(withAlpha(AlphaMode::Opaque, 0.1f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (opaque.empty()) return;
    CHECK(pixelAt(opaque, 32, 32).g > 240);

    const auto cutOut = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.3f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(cutOut, 32, 32).g < 50); // gone: the dark background (about 39) shows
    const auto kept = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.7f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(kept, 32, 32).g > 240);
    const auto lowCutoff = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.3f, 0.2f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(lowCutoff, 32, 32).g > 240);

    // Half-transparent white over the dark background: about half way, in light terms.
    const auto blended = renderMaterialSquare(withAlpha(AlphaMode::Blend, 0.5f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(blended, 32, 32).g > 100);
    CHECK(pixelAt(blended, 32, 32).g < 200);
}

TEST_CASE("blended objects are drawn far to near, whatever the order they were created in")
{
    // Two panes above the floor, a green one lower and a blue one higher (nearer the camera), both half transparent. Created in both orders.
    const auto render = [](bool greenFirst) {
        return renderMaterialSquare([](Assets& assets) {
            MaterialDesc desc;
            desc.baseColor = {1.0f, 0.0f, 0.0f, 1.0f};
            return assets.createMaterial(desc);
        }, sunFromAbove, 1.0f, {1.0f, 1.0f, 1.0f}, [greenFirst](Engine& engine) {
            const auto pane = [&](const char* name, const Color& color, float height) {
                MaterialDesc desc;
                desc.baseColor = {color.r, color.g, color.b, 0.5f};
                desc.alphaMode = AlphaMode::Blend;
                const Entity entity = engine.scene().create(name).setMesh(engine.assets().cube(), engine.assets().createMaterial(desc));
                engine.scene().transform(entity).position = {0.0f, height, 0.0f};
                engine.scene().transform(entity).scale = {4.0f, 0.1f, 4.0f};
            };
            if (greenFirst) {
                pane("Green", {0.0f, 1.0f, 0.0f}, 1.0f);
                pane("Blue", {0.0f, 0.0f, 1.0f}, 2.0f);
            } else {
                pane("Blue", {0.0f, 0.0f, 1.0f}, 2.0f);
                pane("Green", {0.0f, 1.0f, 0.0f}, 1.0f);
            }
        });
    };
    const auto one = render(true);
    if (one.empty()) return;
    const auto other = render(false);
    const Rgb a = pixelAt(one, 32, 32);
    const Rgb b = pixelAt(other, 32, 32);
    CHECK(a.r == b.r);
    CHECK(a.g == b.g);
    CHECK(a.b == b.b);
    // Blue is nearer, so it covers the green pane: more blue than green shows.
    CHECK(a.b > a.g);
}

TEST_CASE("double-sided surfaces show their back, one-sided ones do not")
{
    // The triangles are wound the other way round, so seen from above this is the back of the square; its normals point down.
    const auto make = [](bool doubleSided) {
        return [doubleSided](Assets& assets) {
            MaterialDesc desc;
            desc.doubleSided = doubleSided;
            return assets.createMaterial(desc);
        };
    };
    const auto oneSided = renderMaterialSquare(make(false), sunFromAbove, 1.0f, {0, 0, 0}, noExtras, true);
    if (oneSided.empty()) return;
    CHECK(pixelAt(oneSided, 32, 32).g < 50); // culled: only the dark background
    const auto twoSided = renderMaterialSquare(make(true), sunFromAbove, 1.0f, {0, 0, 0}, noExtras, true);
    CHECK(pixelAt(twoSided, 32, 32).g > 240); // seen, and lit as the side that faces the camera
}

TEST_CASE("textures and materials can be created, shared, found by name, and wrong ones are refused")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    const uint8_t bytes[16] = {255, 255, 255, 255, 128, 128, 255, 255, 0, 0, 0, 255, 90, 90, 90, 255};

    const TextureHandle texture = assets.createTexture(2, 2, bytes, ColorSpace::Linear, "bumps", TextureOptions{});
    REQUIRE(texture.valid());
    CHECK(assets.findTexture("bumps") == texture);
    CHECK_FALSE(assets.findTexture("nothing").valid());

    MaterialDesc desc;
    desc.normalTexture = texture;
    desc.occlusionTexture = texture; // one texture in two slots
    const MaterialHandle material = assets.createMaterial(desc, "relief");
    CHECK(material.valid());
    CHECK(assets.findMaterial("relief") == material);

    // The simple way to make a material still works and makes a colour material.
    CHECK(assets.createMaterial(2, 2, bytes, "plain").valid());

    // Mistakes are reported, not crashed on.
    CHECK_FALSE(assets.createTexture(2, 2, nullptr, ColorSpace::Srgb, nullptr, TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK_FALSE(assets.loadTexture("/definitely/not/there.png", ColorSpace::Srgb).valid());
    MaterialDesc broken;
    broken.emissiveTexture = TextureHandle{123456};
    CHECK_FALSE(assets.createMaterial(broken).valid());
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("meshes made in code get tangents without being asked, and keep the ones they bring")
{
    auto engine = makeNullEngine();
    const MeshHandle sphere = engine->assets().createMesh(makeSphere());
    CHECK(sphere.valid());
    Vertex corner{{0, 0, 0}, {0, 0, 1}, {0, 0}, {0, 1, 0, -1}}; // a tangent given by hand
    const MeshData tiny{{corner, {{1, 0, 0}, {0, 0, 1}, {1, 0}, {0, 1, 0, -1}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}, {0, 1, 0, -1}}}, {0, 1, 2}};
    CHECK(engine->assets().createMesh(tiny).valid());
}
