// Tests of the public API: reflections in screen space. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 240;
    constexpr int height = 135;

    struct Options {
        bool ssr{true};
        float floorRoughness{0.05f};
        float floorMetallic{1.0f};
        float intensity{1.0f};
        float distance{30.0f};
        int msaa{1};
    };

    // A polished floor, a red lamp-lit cube standing on it, a camera above looking along the floor: the cube's reflection is in the floor, under the cube.
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = options.msaa;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.ssr = options.ssr;
        config.settings.graphics.ssrIntensity = options.intensity;
        config.settings.graphics.ssrDistance = options.distance;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.1f, 0.1f, 0.1f});
        MaterialDesc polished;
        polished.baseColor = {0.6f, 0.6f, 0.6f, 1.0f};
        polished.metallic = options.floorMetallic;
        polished.roughness = options.floorRoughness;
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 40.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor), engine->assets().createMaterial(polished, "polished"));
        MaterialDesc red;
        red.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        red.emissive = {3.0f, 0.1f, 0.1f, 1.0f}; // a red light: easy to find
        const EntityId cube = scene.create("Cube").setMesh(engine->assets().cube(), engine->assets().createMaterial(red, "red"));
        scene.transform(cube).position = {0.0f, 1.0f, -4.0f};
        scene.transform(cube).scale = {2.0f, 2.0f, 2.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(50.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
        scene.transform(camera).position = {0.0f, 3.0f, 6.0f};
        scene.transform(camera).rotation = Quat::lookRotation(normalize(Vec3{0.0f, -0.3f, -1.0f}));
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    // How much red there is in the rows from `fromRow` down: the sum of the red channel.
    long redBelow(const std::vector<uint8_t>& picture, int fromRow)
    {
        long sum = 0;
        for (int y = fromRow; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t at = (static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4;
                sum += picture[at]; // the red channel: it only goes up with more red light until it is clipped
            }
        }
        return sum;
    }

    // The row where the red cube ends (its lowest row of strong red).
    int cubeBottom(const std::vector<uint8_t>& picture)
    {
        int bottom = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t at = (static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4;
                if (picture[at] > 200 && picture[at + 1] < 150 && picture[at + 2] < 150) bottom = std::max(bottom, y); // the red light, clipped to a pink
            }
        }
        return bottom;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("a polished floor shows the red cube under it, and without the setting it does not")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    const int bottom = cubeBottom(without); // the foot of the cube: what is below it is floor
    REQUIRE(bottom > 0);
    const std::vector<uint8_t> with = render({true});
    CHECK(redBelow(with, bottom + 3) > redBelow(without, bottom + 3) + 3000); // the reflection is below the cube's foot
}

TEST_CASE("a rough, plain floor does not reflect, and the picture is the same with the setting on")
{
    const std::vector<uint8_t> off = render({false, 1.0f, 0.0f});
    if (off.empty()) return; // no GPU
    CHECK(differing(render({true, 1.0f, 0.0f}), off) == 0);
}

TEST_CASE("more intensity gives more reflection, and none gives the picture without")
{
    const std::vector<uint8_t> off = render({false});
    if (off.empty()) return; // no GPU
    const int from = cubeBottom(off) + 3;
    const long weak = redBelow(render({true, 0.05f, 1.0f, 0.3f}), from);
    const long strong = redBelow(render({true, 0.05f, 1.0f, 1.5f}), from);
    CHECK(weak > redBelow(off, from));
    CHECK(strong > weak);
    CHECK(differing(render({true, 0.05f, 1.0f, 0.0f}), off) == 0);
}

TEST_CASE("reflections work with anti-aliasing, whose own depth no shader can read")
{
    const std::vector<uint8_t> off = render({false, 0.05f, 1.0f, 1.0f, 30.0f, 4});
    if (off.empty()) return; // no GPU
    const std::vector<uint8_t> on = render({true, 0.05f, 1.0f, 1.0f, 30.0f, 4});
    CHECK(redBelow(on, cubeBottom(off) + 3) > redBelow(off, cubeBottom(off) + 3) + 3000);
}

TEST_CASE("reflections are a graphics setting: off by default, 20 metres and an intensity of 1, limited to their ranges, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.ssr);
    CHECK(defaults.graphics.ssrDistance == 20.0f);
    CHECK(defaults.graphics.ssrIntensity == 1.0f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.ssr = true;
    settings.graphics.ssrDistance = 5000.0f;
    settings.graphics.ssrIntensity = 50.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssr);
    CHECK(engine->settings().graphics.ssrDistance == maximumSsrDistance);
    CHECK(engine->settings().graphics.ssrIntensity == maximumSsrIntensity);
    settings.graphics.ssrDistance = 0.0f;
    settings.graphics.ssrIntensity = -1.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssrDistance == minimumSsrDistance);
    CHECK(engine->settings().graphics.ssrIntensity == 0.0f);
}
