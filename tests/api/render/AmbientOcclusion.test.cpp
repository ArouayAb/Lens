// Tests of the public API: ambient occlusion. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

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
        bool ssao{true};
        float radius{0.8f};
        float intensity{1.0f};
        int msaa{1};
        bool cube{true};
    };

    // A grey floor seen from above at an angle, with a cube standing on it, lit by the ambient light only (the sun gives nothing): all the shading there is is the occlusion.
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = options.msaa;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.ssao = options.ssao;
        config.settings.graphics.ssaoRadius = options.radius;
        config.settings.graphics.ssaoIntensity = options.intensity;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        engine->scene().setAmbient({0.8f, 0.8f, 0.8f});
        MaterialDesc grey;
        grey.baseColor = {0.5f, 0.5f, 0.5f, 1.0f};
        grey.roughness = 1.0f;
        const MaterialHandle material = engine->assets().createMaterial(grey, "grey");
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 40.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor), material);
        if (options.cube) {
            const EntityId cube = scene.create("Cube").setMesh(engine->assets().cube(), material);
            scene.transform(cube).position = {0.0f, 1.0f, 0.0f};
            scene.transform(cube).scale = {2.0f, 2.0f, 2.0f};
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(45.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
        scene.transform(camera).position = {0.0f, 6.0f, 8.0f};
        scene.transform(camera).rotation = Quat::lookRotation(normalize(Vec3{0.0f, -0.6f, -1.0f}));
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    int green(const std::vector<uint8_t>& picture, int x, int y) { return picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1]; }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("the floor is darker at the foot of a cube and as bright as ever far from it")
{
    const std::vector<uint8_t> flat = render({false});
    if (flat.empty()) return; // no GPU
    const std::vector<uint8_t> occluded = render({true});
    REQUIRE(flat.size() == occluded.size());
    // Find the floor pixels next to the cube's base by scanning for where the picture got darker, and the far floor in a corner.
    int darkest = 0;
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) darkest = std::max(darkest, green(flat, x, y) - green(occluded, x, y));
    CHECK(darkest > 25); // a crease is clearly darker
    CHECK(std::abs(green(occluded, 5, 5) - green(flat, 5, 5)) <= 1);                   // the far corner: open floor
    CHECK(std::abs(green(occluded, width - 6, height - 6) - green(flat, width - 6, height - 6)) <= 1);
    // Never brighter than without.
    int brighter = 0;
    for (size_t i = 0; i + 3 < flat.size(); i += 4) brighter += occluded[i + 1] > flat[i + 1] ? 1 : 0;
    CHECK(brighter == 0);
}

TEST_CASE("a floor with nothing on it is not darkened")
{
    const std::vector<uint8_t> flatEmpty = render({false, 0.8f, 1.0f, 1, false});
    if (flatEmpty.empty()) return; // no GPU
    const std::vector<uint8_t> floorOnly = render({true, 0.8f, 1.0f, 1, false});
    REQUIRE(floorOnly.size() == flatEmpty.size());
    int most = 0;
    for (size_t i = 0; i < floorOnly.size(); ++i) most = std::max(most, std::abs(static_cast<int>(floorOnly[i]) - static_cast<int>(flatEmpty[i])));
    CHECK(most <= 1); // a flat floor hides no sky: not a level of difference, anywhere, even far away at a slant
}

TEST_CASE("a bigger radius and a higher intensity darken more, and an intensity of 0 gives no occlusion")
{
    const std::vector<uint8_t> flat = render({false});
    if (flat.empty()) return; // no GPU
    const auto lost = [&](const std::vector<uint8_t>& picture) {
        long total = 0;
        for (size_t i = 0; i + 3 < flat.size(); i += 4) total += flat[i + 1] - picture[i + 1];
        return total;
    };
    const long small = lost(render({true, 0.3f, 1.0f}));
    const long big = lost(render({true, 1.5f, 1.0f}));
    const long strong = lost(render({true, 0.8f, 2.5f}));
    const long normal = lost(render({true, 0.8f, 1.0f}));
    CHECK(small > 0);
    CHECK(big > small);
    CHECK(strong > normal);
    CHECK(differing(render({true, 0.8f, 0.0f}), flat) == 0);
}

TEST_CASE("it works with anti-aliasing, whose own depth no shader can read")
{
    const std::vector<uint8_t> flat = render({false, 0.8f, 1.0f, 4});
    if (flat.empty()) return; // no GPU
    const std::vector<uint8_t> occluded = render({true, 0.8f, 1.0f, 4});
    int darkest = 0;
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) darkest = std::max(darkest, green(flat, x, y) - green(occluded, x, y));
    CHECK(darkest > 25);
}

TEST_CASE("ambient occlusion is a graphics setting: off by default, a radius of half a metre and an intensity of 1, limited to their ranges, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.ssao);
    CHECK(defaults.graphics.ssaoRadius == 0.5f);
    CHECK(defaults.graphics.ssaoIntensity == 1.0f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.ssao = true;
    settings.graphics.ssaoRadius = 100.0f;
    settings.graphics.ssaoIntensity = 100.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssao);
    CHECK(engine->settings().graphics.ssaoRadius == maximumSsaoRadius);
    CHECK(engine->settings().graphics.ssaoIntensity == maximumSsaoIntensity);
    settings.graphics.ssaoRadius = 0.0f;
    settings.graphics.ssaoIntensity = -1.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssaoRadius == minimumSsaoRadius);
    CHECK(engine->settings().graphics.ssaoIntensity == 0.0f);
}
