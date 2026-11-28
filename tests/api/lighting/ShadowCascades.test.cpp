// Tests of the public API: the sun's shadow in cascades. The pictures are drawn on a real GPU (the tests skip where there is none).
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
        ShadowQuality quality{ShadowQuality::High};
        int cascades{3};
        float distance{100.0f};
        bool culling{true};
        bool nearCube{true};
        bool farCube{true};
    };

    // A big floor, a camera a little above it looking along it, and two cubes: one near the camera and one far from it, 45 metres away. The sun is low enough for long shadows.
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = options.quality;
        config.settings.graphics.shadowCascades = options.cascades;
        config.settings.graphics.shadowDistance = options.distance;
        config.settings.graphics.culling = options.culling;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 150.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor));
        if (options.nearCube) {
            const EntityId near = scene.create("Near").setMesh(engine->assets().cube());
            scene.transform(near).position = {-1.5f, 1.0f, -5.0f};
            scene.transform(near).scale = {2.0f, 2.0f, 2.0f};
        }
        if (options.farCube) {
            const EntityId far = scene.create("Far").setMesh(engine->assets().cube());
            scene.transform(far).position = {2.0f, 3.0f, -45.0f};
            scene.transform(far).scale = {6.0f, 6.0f, 6.0f};
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(50.0f), .nearPlane = 0.2f, .farPlane = 150.0f});
        scene.transform(camera).position = {0.0f, 2.5f, 5.0f};
        scene.transform(camera).rotation = Quat::lookRotation(normalize(Vec3{0.0f, -0.12f, -1.0f}));
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.5f, -0.6f, -0.2f}, .intensity = 3.0f});
        return engine->renderToImage({width, height});
    }

    // How many values of the picture differ by more than a little from the other's, in rows `from` up to `to` (from the top).
    size_t differingRows(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int from, int to)
    {
        size_t count = 0;
        for (int row = from; row < to; ++row) {
            for (int column = 0; column < width; ++column) {
                const size_t at = (static_cast<size_t>(row) * width + static_cast<size_t>(column)) * 4;
                for (size_t channel = 0; channel < 3; ++channel) count += std::abs(static_cast<int>(a[at + channel]) - static_cast<int>(b[at + channel])) > 12 ? 1 : 0;
            }
        }
        return count;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("the shadows of things near the camera and of things far from it are both there, with any number of cascades")
{
    const std::vector<uint8_t> unlit = render({ShadowQuality::Off});
    if (unlit.empty()) return; // no GPU
    for (const int cascades : {1, 2, 3, 4}) {
        const std::vector<uint8_t> lit = render({ShadowQuality::High, cascades});
        INFO("cascades: ", cascades);
        // The near cube's shadow is in the lower part of the picture, and the far cube's, which is far in front of the camera, near the horizon.
        CHECK(differingRows(lit, unlit, 80, height) > 300);
        CHECK(differingRows(lit, unlit, 50, 80) > 30);
    }
}

TEST_CASE("beyond the distance of the shadows everything is lit, and inside it a shadow is there")
{
    const std::vector<uint8_t> unlit = render({ShadowQuality::Off, 3, 100.0f, true, false, true});
    if (unlit.empty()) return; // no GPU
    // Only the far cube, 45 metres away. With shadows that reach 20 metres it throws none: the picture is as unlit as without shadows. With shadows that reach 100 it throws one.
    CHECK(differing(render({ShadowQuality::High, 3, 20.0f, true, false, true}), unlit) == 0);
    CHECK(differingRows(render({ShadowQuality::High, 3, 100.0f, true, false, true}), unlit, 0, height) > 15);
}

TEST_CASE("culling the casters of the cascades does not change the picture, pixel for pixel")
{
    const std::vector<uint8_t> with = render({ShadowQuality::High, 3, 100.0f, true});
    if (with.empty()) return; // no GPU
    const std::vector<uint8_t> without = render({ShadowQuality::High, 3, 100.0f, false});
    CHECK(differing(with, without) == 0);
}

TEST_CASE("the cascades are graphics settings: three by default and 100 metres, limited to their ranges, saved and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.shadowCascades == 3);
    CHECK(defaults.graphics.shadowDistance == 100.0f);

    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.shadowCascades = 9;
    settings.graphics.shadowDistance = 100000.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.shadowCascades == 4);
    CHECK(engine->settings().graphics.shadowDistance == maximumShadowDistance);
    settings.graphics.shadowCascades = 0;
    settings.graphics.shadowDistance = -5.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.shadowCascades == 1);
    CHECK(engine->settings().graphics.shadowDistance >= minimumShadowDistance);
}
