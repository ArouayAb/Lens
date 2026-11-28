// Tests of the public API: global illumination in screen space. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <algorithm>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    struct Options {
        bool ssgi{true};
        float intensity{1.0f};
        float radius{2.0f};
        bool taa{false};
        bool probes{false}; // a baked light probe volume around the floor and the wall
        float lamp{4.0f};   // how red the wall glows (a dim one keeps the floor from reaching white, which hides how much light was added)
    };

    // A white floor under a dim sun, and a wall at the right side that glows red (an emissive red surface): the floor next to the wall can be lit by the wall only by a bounce. The camera looks down from above.
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.taa = options.taa;
        config.settings.graphics.ssgi = options.ssgi;
        config.settings.graphics.ssgiIntensity = options.intensity;
        config.settings.graphics.ssgiRadius = options.radius;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.05f, 0.05f, 0.05f});
        MaterialDesc white;
        white.baseColor = {0.8f, 0.8f, 0.8f, 1.0f};
        white.roughness = 1.0f;
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 30.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor), engine->assets().createMaterial(white, "white"));
        MaterialDesc lamp;
        lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        lamp.emissive = {options.lamp, 0.1f, 0.1f, 1.0f};
        const EntityId wall = scene.create("Wall").setMesh(engine->assets().cube(), engine->assets().createMaterial(lamp, "lamp"));
        scene.transform(wall).position = {5.0f, 2.0f, 0.0f};
        scene.transform(wall).scale = {0.5f, 4.0f, 10.0f};
        scene.create("Sun").setLight({.direction = {0.3f, -1.0f, 0.2f}, .intensity = 0.4f});
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, 9.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
        scene.setActiveCamera(camera);
        if (options.probes) {
            LightProbeVolume volume;
            volume.size = {12.0f, 4.0f, 12.0f};
            volume.countX = 7;
            volume.countY = 3;
            volume.countZ = 7;
            const EntityId room = scene.create("Room").setLightProbeVolume(volume);
            scene.transform(room).position = {0.0f, 2.0f, 0.0f};
            engine->bakeLightProbes();
        }
        return engine->renderToImage({width, height});
    }

    int channel(const std::vector<uint8_t>& p, int x, int y, size_t c) { return p[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + c]; }

    // The mean of a channel over a block of the picture.
    double mean(const std::vector<uint8_t>& p, int x0, int x1, int y0, int y1, size_t c)
    {
        double sum = 0.0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) sum += channel(p, x, y, c);
        return sum / static_cast<double>((x1 - x0) * (y1 - y0));
    }

    constexpr int nearX0 = 104; // the floor 3 to 4.5 metres from the middle, next to the wall at 5
    constexpr int nearX1 = 116;
    constexpr int farX0 = 30;   // and the floor on the other side of the picture
    constexpr int farX1 = 42;

} // namespace

TEST_CASE("a red wall tints the floor next to it, more than the floor far from it, and the rest of the picture stays")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    const std::vector<uint8_t> with = render({true});
    const double nearGain = mean(with, nearX0, nearX1, 30, 60, 0) - mean(without, nearX0, nearX1, 30, 60, 0);
    const double farGain = mean(with, farX0, farX1, 30, 60, 0) - mean(without, farX0, farX1, 30, 60, 0);
    MESSAGE("red gain near the wall ", nearGain, ", far from it ", farGain);
    CHECK(nearGain > 8.0);          // the floor next to the wall is redder
    CHECK(nearGain > farGain + 6.0); // and more than the floor far from it
    // Red light on a white floor is red: green and blue gain much less than red.
    const double greenGain = mean(with, nearX0, nearX1, 30, 60, 1) - mean(without, nearX0, nearX1, 30, 60, 1);
    CHECK(greenGain < nearGain * 0.4);
}

TEST_CASE("an intensity of 0 is the picture without it, to the bit, and more intensity gives more light")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return;
    CHECK(render({true, 0.0f}) == without);
    const double one = mean(render({true, 1.0f}), nearX0, nearX1, 30, 60, 0);
    const double two = mean(render({true, 2.0f}), nearX0, nearX1, 30, 60, 0);
    CHECK(two > one + 3.0);
}

TEST_CASE("a short ray reaches less: a radius smaller than the way to the wall finds nothing there")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return;
    // The floor at 3.2 to 3.8 metres is 1.2 to 1.8 metres from the wall, so a ray of half a metre does not find it.
    const double shortGain = mean(render({true, 1.0f, 0.5f}), 104, 110, 30, 60, 0) - mean(without, 104, 110, 30, 60, 0);
    const double longGain = mean(render({true, 1.0f, 3.0f}), 104, 110, 30, 60, 0) - mean(without, 104, 110, 30, 60, 0);
    CHECK(longGain > shortGain + 3.0);
}

TEST_CASE("with light probes the rays that meet the wall replace the probes' light there, so the wall is not counted twice")
{
    constexpr float dim = 0.6f; // the floor stays well under white
    Options none{false};
    none.lamp = dim;
    const std::vector<uint8_t> nothing = render(none);
    if (nothing.empty()) return;
    // The floor within a metre of the wall (pixels 111 to 119), where most of the rays of the global illumination find it.
    const auto gain = [&](const std::vector<uint8_t>& picture) { return mean(picture, 111, 119, 30, 60, 0) - mean(nothing, 111, 119, 30, 60, 0); };
    Options probesOnly = none;
    probesOnly.probes = true;
    Options screenOnly = none;
    screenOnly.ssgi = true;
    Options both = screenOnly;
    both.probes = true;
    const double probes = gain(render(probesOnly));
    const double screen = gain(render(screenOnly));
    const double combined = gain(render(both));
    MESSAGE("floor red level without anything: ", mean(nothing, 111, 119, 30, 60, 0));
    MESSAGE("red gain: probes ", probes, ", screen ", screen, ", both ", combined, ", the two added ", probes + screen);
    CHECK(probes > 3.0); // each finds the wall by itself
    CHECK(screen > 3.0);
    CHECK(combined > std::max(probes, screen) * 0.9); // both together is not less than either alone
    CHECK(combined < probes + screen - 0.25 * std::min(probes, screen)); // and it is not the two added: the wall is counted once
}

TEST_CASE("it works with temporal anti-aliasing, which blends the frames the light is made from")
{
    const std::vector<uint8_t> without = render({false, 1.0f, 2.0f, true});
    if (without.empty()) return;
    const std::vector<uint8_t> with = render({true, 1.0f, 2.0f, true});
    CHECK(mean(with, nearX0, nearX1, 30, 60, 0) > mean(without, nearX0, nearX1, 30, 60, 0) + 5.0);
}

TEST_CASE("global illumination is a graphics setting: off by default, 2 metres and 1, limited to their ranges, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.ssgi);
    CHECK(defaults.graphics.ssgiRadius == 2.0f);
    CHECK(defaults.graphics.ssgiIntensity == 1.0f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.ssgi = true;
    settings.graphics.ssgiRadius = 1000.0f;
    settings.graphics.ssgiIntensity = 100.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssgi);
    CHECK(engine->settings().graphics.ssgiRadius == maximumSsgiRadius);
    CHECK(engine->settings().graphics.ssgiIntensity == maximumSsgiIntensity);
    settings.graphics.ssgiRadius = 0.0f;
    settings.graphics.ssgiIntensity = -3.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.ssgiRadius == minimumSsgiRadius);
    CHECK(engine->settings().graphics.ssgiIntensity == 0.0f);
}
