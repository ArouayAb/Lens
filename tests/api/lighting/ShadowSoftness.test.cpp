// Tests of the public API: soft shadows. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <algorithm>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 480;
    constexpr int height = 270;

    struct Options {
        float softness{1.0f};
        int cascades{3};
        float raised{3.0f}; // how high above the floor the second cube hangs
        bool restingCube{true};
        bool shadows{true};
    };

    // A grey floor seen from above at an angle, a cube standing on it (its shadow is sharp where it touches the floor) and another that hangs above it (its shadow is wide and soft).
    std::vector<uint8_t> render(const Options& options)
    {
        const ShadowQuality quality = options.shadows ? ShadowQuality::High : ShadowQuality::Off;
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = quality;
        config.settings.graphics.shadowCascades = options.cascades;
        config.settings.graphics.shadowSoftness = options.softness;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        MaterialDesc grey;
        grey.baseColor = {0.35f, 0.35f, 0.35f, 1.0f};
        grey.roughness = 1.0f;
        const MaterialHandle material = engine->assets().createMaterial(grey, "grey");
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 60.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor), material);
        if (options.restingCube) {
            const EntityId resting = scene.create("Resting").setMesh(engine->assets().cube(), material);
            scene.transform(resting).position = {-2.5f, 1.0f, 0.0f};
            scene.transform(resting).scale = {2.0f, 2.0f, 2.0f};
        }
        const EntityId hanging = scene.create("Hanging").setMesh(engine->assets().cube(), material);
        scene.transform(hanging).position = {2.5f, 1.0f + options.raised, 0.0f};
        scene.transform(hanging).scale = {2.0f, 2.0f, 2.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(45.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
        scene.transform(camera).position = {0.0f, 9.0f, 11.0f};
        scene.transform(camera).rotation = Quat::lookRotation(normalize(Vec3{0.0f, -0.65f, -1.0f}));
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {-0.35f, -0.8f, -0.45f}, .intensity = 2.5f});
        return engine->renderToImage({width, height});
    }

    // How many pixels of a picture are in the edge of a shadow: darker than the same scene without shadows, by more than a tenth and less than nine tenths of the darkest.
    size_t edgePixels(const std::vector<uint8_t>& picture, const std::vector<uint8_t>& unlit)
    {
        int deepest = 0;
        for (size_t at = 0; at + 3 < picture.size(); at += 4) deepest = std::max(deepest, static_cast<int>(unlit[at + 1]) - static_cast<int>(picture[at + 1]));
        size_t between = 0;
        for (size_t at = 0; at + 3 < picture.size(); at += 4) {
            const int darker = static_cast<int>(unlit[at + 1]) - static_cast<int>(picture[at + 1]);
            if (darker > deepest / 10 && darker < deepest * 9 / 10) ++between;
        }
        MESSAGE("deepest ", deepest, ", edge pixels ", between);
        return between;
    }

    // The difference between the lightest and the darkest of a block of the picture (the green channel): 0 for a flat colour.
    int spread(const std::vector<uint8_t>& picture, int x0, int y0, int x1, int y1)
    {
        int lowest = 255, highest = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const int value = picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1];
                lowest = std::min(lowest, value);
                highest = std::max(highest, value);
            }
        }
        return highest - lowest;
    }

    // The same scene without shadows: what each pixel would be in the light.
    std::vector<uint8_t> renderUnlit(Options options)
    {
        options.shadows = false;
        return render(options);
    }

} // namespace

TEST_CASE("the edge of a shadow takes more of the picture the softer the sun is")
{
    const std::vector<uint8_t> hard = render({0.0f, 3, 3.0f, false});
    if (hard.empty()) return; // no GPU
    const std::vector<uint8_t> unlit = renderUnlit({1.0f, 3, 3.0f, false});
    const size_t sharp = edgePixels(hard, unlit);
    const size_t soft = edgePixels(render({1.0f, 3, 3.0f, false}), unlit);
    const size_t softer = edgePixels(render({4.0f, 3, 3.0f, false}), unlit);
    CHECK(soft > sharp);
    CHECK(softer > soft * 2);
    CHECK(softer > sharp * 4);
}

TEST_CASE("a shadow is sharp where the thing that casts it is near what it falls on, and soft where it is high above it")
{
    const std::vector<uint8_t> unlit = renderUnlit({2.0f, 3, 0.05f, false});
    if (unlit.empty()) return; // no GPU
    const size_t touching = edgePixels(render({2.0f, 3, 0.05f, false}), unlit);
    const std::vector<uint8_t> unlitHigh = renderUnlit({2.0f, 3, 6.0f, false});
    const size_t high = edgePixels(render({2.0f, 3, 6.0f, false}), unlitHigh);
    CHECK(high > touching * 2);
}

TEST_CASE("the faces and the floor stay flat in the light: no stripes or grain of a shadow that falls on what casts it, at any softness and with any cascades")
{
    for (const int cascades : {1, 3}) {
        for (const float softness : {0.0f, 1.0f, 4.0f}) {
            const std::vector<uint8_t> picture = render({softness, cascades, 3.0f, true});
            if (picture.empty()) return; // no GPU
            INFO("cascades ", cascades, ", softness ", softness);
            CHECK(spread(picture, 155, 150, 195, 178) <= 3); // a lit face of the cube on the floor
            CHECK(spread(picture, 20, 20, 120, 60) <= 3);    // the floor, far from any shadow
        }
    }
}

TEST_CASE("the softness is a graphics setting: 1 degree by default, limited to 0 to 10, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.shadowSoftness == 1.0f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.shadowSoftness = 50.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.shadowSoftness == maximumShadowSoftness);
    settings.graphics.shadowSoftness = -3.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.shadowSoftness == 0.0f);
}
