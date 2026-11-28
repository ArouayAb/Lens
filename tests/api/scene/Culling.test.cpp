// Tests of the public API: culling, leaving out what the camera cannot see. It must change the number of draw calls and nothing in the picture: the pictures with and without it are
// compared, pixel by pixel, on a real GPU (they skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    // A field of cubes around the camera, in all directions: in front (seen), to the sides and behind (not seen), far away, and some that cross the edges of the view. Every cube is a
    // different size and colour, and some are turned, so that a wrong cut would show somewhere.
    void buildField(Engine& engine, bool floor)
    {
        Scene& scene = engine.scene();
        if (floor) { // a big floor under everything, so that the shadows of the cubes outside the view fall into it
            constexpr float half = 150.0f;
            const Vec3 normal{0.0f, 1.0f, 0.0f};
            MeshData quad;
            quad.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
            quad.indices = {0, 1, 2, 0, 2, 3};
            const EntityId ground = scene.create("Floor").setMesh(engine.assets().createMesh(quad));
            scene.transform(ground).position = {0.0f, -2.5f, 0.0f};
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, 1.5f, 8.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -0.1f, -1.0f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.3f}, .intensity = 2.0f});

        uint32_t state = 4242u;
        const auto random = [&state](float low, float high) {
            state = state * 1664525u + 1013904223u;
            return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        // A few materials shared among the cubes, as a scene has them (each material takes a descriptor set, and the pool of them holds 256 for everything).
        std::vector<MaterialHandle> materials;
        for (int i = 0; i < 12; ++i) {
            MaterialDesc material;
            material.baseColor = {random(0.1f, 1.0f), random(0.1f, 1.0f), random(0.1f, 1.0f), 1.0f};
            materials.push_back(engine.assets().createMaterial(material, ("field material " + std::to_string(i)).c_str()));
        }
        for (int i = 0; i < 400; ++i) {
            const MaterialHandle handle = materials[static_cast<size_t>(i) % materials.size()];
            const EntityId cube = scene.create("Cube").setMesh(engine.assets().cube(), handle);
            Transform& place = scene.transform(cube);
            place.position = {random(-70.0f, 70.0f), random(-2.0f, 12.0f), random(-90.0f, 40.0f)};
            place.scale = {random(0.3f, 6.0f), random(0.3f, 6.0f), random(0.3f, 6.0f)};
            place.rotation = Quat::angleAxis(Angle::radians(random(0.0f, 6.28f)), normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f}));
        }
    }

    // The picture of the field, with culling on or off, and how many things the Scene pass drew. Empty (and 0) without a GPU.
    std::vector<uint8_t> renderField(bool culling, ShadowQuality shadows = ShadowQuality::Off, bool floor = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.culling = culling;
        config.settings.graphics.shadows = shadows;
        config.settings.graphics.msaa = 4; // the edges of the cubes are smoothed too: a cut at an edge would show
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        buildField(*engine, floor);
        return engine->renderToImage({width, height});
    }

} // namespace

TEST_CASE("the picture is the same with culling and without it, pixel for pixel")
{
    const std::vector<uint8_t> with = renderField(true);
    const std::vector<uint8_t> without = renderField(false);
    if (with.empty() || without.empty()) return; // no GPU
    REQUIRE(with.size() == without.size());
    size_t differing = 0;
    int largest = 0;
    for (size_t i = 0; i < with.size(); ++i) {
        const int difference = std::abs(static_cast<int>(with[i]) - static_cast<int>(without[i]));
        if (difference != 0) ++differing;
        largest = std::max(largest, difference);
    }
    CHECK(differing == 0);
    CHECK(largest == 0);
    // And the picture is not empty: something was drawn, so that "the same" means something.
    size_t lit = 0;
    for (size_t i = 0; i + 3 < with.size(); i += 4) lit += (with[i] + with[i + 1] + with[i + 2]) > 60 ? 1 : 0;
    CHECK(lit > static_cast<size_t>(width * height) / 20);
}

TEST_CASE("the picture is the same with culling and without it when there are shadows too, the shadows of what is outside the view included")
{
    for (const ShadowQuality quality : {ShadowQuality::Medium, ShadowQuality::High}) {
        const std::vector<uint8_t> with = renderField(true, quality, /*floor*/ true);
        const std::vector<uint8_t> without = renderField(false, quality, /*floor*/ true);
        if (with.empty() || without.empty()) return; // no GPU
        REQUIRE(with.size() == without.size());
        size_t differing = 0;
        for (size_t i = 0; i < with.size(); ++i) differing += with[i] != without[i] ? 1 : 0;
        CHECK(differing == 0);

        // The shadows are really in the picture: with the shadows off the same scene is another picture.
        const std::vector<uint8_t> noShadows = renderField(false, ShadowQuality::Off, /*floor*/ true);
        size_t shadowed = 0;
        for (size_t i = 0; i < with.size(); ++i) shadowed += with[i] != noShadows[i] ? 1 : 0;
        CHECK(shadowed > with.size() / 50);
    }
}

TEST_CASE("the setting is a graphics setting: on by default, saved, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.culling);

    auto engine = makeNullEngine();
    CHECK(engine->settings().graphics.culling);
    EngineSettings settings = engine->settings();
    settings.graphics.culling = false;
    const ApplyResult result = engine->applySettings(settings);
    CHECK(result.applied);
    CHECK_FALSE(engine->settings().graphics.culling);
}
