// Tests of the public API: instancing, drawing the objects that share a mesh and a material in one call. It must change the number of draw calls and nothing in the picture: the
// pictures with and without it are compared, pixel by pixel, on a real GPU (they skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    // A field of cubes of a few materials, all turned and scaled differently, so that a wrong matrix for an instance would show.
    void buildField(Engine& engine, bool floor)
    {
        Scene& scene = engine.scene();
        if (floor) {
            constexpr float half = 100.0f;
            const Vec3 normal{0.0f, 1.0f, 0.0f};
            MeshData quad;
            quad.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
            quad.indices = {0, 1, 2, 0, 2, 3};
            const EntityId ground = scene.create("Floor").setMesh(engine.assets().createMesh(quad));
            scene.transform(ground).position = {0.0f, -2.5f, 0.0f};
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 80.0f});
        scene.transform(camera).position = {0.0f, 1.5f, 8.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -0.1f, -1.0f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {-0.4f, -1.0f, -0.3f}, .intensity = 2.0f});

        uint32_t state = 777u;
        const auto random = [&state](float low, float high) {
            state = state * 1664525u + 1013904223u;
            return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        std::vector<MaterialHandle> materials;
        for (int i = 0; i < 4; ++i) {
            MaterialDesc material;
            material.baseColor = {random(0.1f, 1.0f), random(0.1f, 1.0f), random(0.1f, 1.0f), 1.0f};
            materials.push_back(engine.assets().createMaterial(material, ("material " + std::to_string(i)).c_str()));
        }
        MaterialDesc glass;
        glass.baseColor = {0.3f, 0.6f, 1.0f, 0.4f};
        glass.alphaMode = AlphaMode::Blend;
        const MaterialHandle glassHandle = engine.assets().createMaterial(glass, "glass");
        for (int i = 0; i < 120; ++i) {
            const MaterialHandle handle = i % 10 == 0 ? glassHandle : materials[static_cast<size_t>(i) % materials.size()];
            const EntityId cube = scene.create("Cube").setMesh(engine.assets().cube(), handle);
            Transform& place = scene.transform(cube);
            place.position = {random(-14.0f, 14.0f), random(-2.0f, 6.0f), random(-30.0f, 4.0f)};
            place.scale = {random(0.3f, 2.5f), random(0.3f, 2.5f), random(0.3f, 2.5f)};
            place.rotation = Quat::angleAxis(Angle::radians(random(0.0f, 6.28f)), normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f}));
        }
    }

    // The picture of the field, with instancing on or off. Empty without a GPU.
    std::vector<uint8_t> renderField(bool instancing, ShadowQuality shadows = ShadowQuality::Off, bool floor = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.instancing = instancing;
        config.settings.graphics.shadows = shadows;
        config.settings.graphics.msaa = 4;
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

    // How many pixels differ, and how many are lit (so that "the same" is not two empty pictures).
    void expectSame(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        REQUIRE(a.size() == b.size());
        size_t differing = 0;
        for (size_t i = 0; i < a.size(); ++i) differing += a[i] != b[i] ? 1 : 0;
        CHECK(differing == 0);
        size_t lit = 0;
        for (size_t i = 0; i + 3 < a.size(); i += 4) lit += (a[i] + a[i + 1] + a[i + 2]) > 60 ? 1 : 0;
        CHECK(lit > static_cast<size_t>(width * height) / 20);
    }

} // namespace

TEST_CASE("the picture is the same with instancing and without it, pixel for pixel, glass included")
{
    const std::vector<uint8_t> with = renderField(true);
    const std::vector<uint8_t> without = renderField(false);
    if (with.empty() || without.empty()) return; // no GPU
    expectSame(with, without);
}

TEST_CASE("the picture is the same with instancing and without it when there are shadows too")
{
    for (const ShadowQuality quality : {ShadowQuality::Medium, ShadowQuality::High}) {
        const std::vector<uint8_t> with = renderField(true, quality, /*floor*/ true);
        const std::vector<uint8_t> without = renderField(false, quality, /*floor*/ true);
        if (with.empty() || without.empty()) return; // no GPU
        expectSame(with, without);
        const std::vector<uint8_t> noShadows = renderField(true, ShadowQuality::Off, /*floor*/ true);
        size_t shadowed = 0;
        for (size_t i = 0; i < with.size(); ++i) shadowed += with[i] != noShadows[i] ? 1 : 0;
        CHECK(shadowed > with.size() / 50); // the shadows are really in the picture
    }
}

TEST_CASE("instancing is a graphics setting: on by default, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.instancing);

    auto engine = makeNullEngine();
    CHECK(engine->settings().graphics.instancing);
    EngineSettings settings = engine->settings();
    settings.graphics.instancing = false;
    const ApplyResult result = engine->applySettings(settings);
    CHECK(result.applied);
    CHECK_FALSE(engine->settings().graphics.instancing);
}
