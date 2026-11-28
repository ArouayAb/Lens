// Tests of the public API: bloom, the glow of light that is brighter than white. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 192;
    constexpr int height = 108;

    struct Options {
        bool bloom{false};
        float intensity{0.5f};
        bool hdr{true};
        float glow{8.0f}; // how bright the lamp is (linear light; 1 is white)
    };

    // A lamp in the middle of a dark picture: a cube that gives off light of its own, far brighter than white (or dim, for the test of what does not glow).
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.hdr = options.hdr;
        config.settings.graphics.exposure = -3.0f; // so that what is added to the lamp's light is not cut off at white
        config.settings.graphics.bloom = options.bloom;
        config.settings.graphics.bloomIntensity = options.intensity;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        MaterialDesc lamp;
        lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        lamp.emissive = {options.glow, options.glow * 0.8f, options.glow * 0.5f, 1.0f};
        scene.create("Lamp").setMesh(engine->assets().cube(), engine->assets().createMaterial(lamp, "lamp"));
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(50.0f), .nearPlane = 0.1f, .farPlane = 50.0f});
        scene.transform(camera).position = {0.0f, 0.0f, 6.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, -1.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    // The sum of the green channel over a block of the picture.
    long sum(const std::vector<uint8_t>& picture, int x0, int y0, int x1, int y1)
    {
        long total = 0;
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) total += picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1];
        return total;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("a lamp brighter than white glows into the dark around it, and the far corners stay dark")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    const std::vector<uint8_t> with = render({true, 1.0f});
    // The lamp is in the middle, about 30 pixels across. A ring around it, 16 to 40 pixels from its edge, is black without bloom and has a halo with it.
    const long ringWithout = sum(without, 0, 0, width, height) - sum(without, 70, 30, 122, 78);
    const long ringWith = sum(with, 0, 0, width, height) - sum(with, 70, 30, 122, 78);
    CHECK(ringWith > ringWithout + 2000);
    // The corners are far from the lamp (the glow has a reach of a part of the picture, not of all of it): they are as dark as without it.
    CHECK(sum(with, 0, 0, 12, 12) <= sum(without, 0, 0, 12, 12) + 24);
    CHECK(sum(with, width - 12, height - 12, width, height) <= sum(without, width - 12, height - 12, width, height) + 24);
}

TEST_CASE("more intensity gives more glow, and an intensity of 0 gives the picture without bloom, to the last bit")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    CHECK(differing(render({true, 0.0f}), without) == 0);
    const long weak = sum(render({true, 0.3f}), 0, 0, width, height);
    const long strong = sum(render({true, 1.5f}), 0, 0, width, height);
    CHECK(weak > sum(without, 0, 0, width, height));
    CHECK(strong > weak);
}

TEST_CASE("light that is not brighter than white does not glow: the picture is the same with bloom, and so it is without HDR")
{
    const std::vector<uint8_t> dim = render({false, 0.5f, true, 0.4f});
    if (dim.empty()) return; // no GPU
    CHECK(differing(render({true, 1.0f, true, 0.4f}), dim) == 0);

    // Without HDR nothing is brighter than white, and bloom has nothing to take: the same picture.
    const std::vector<uint8_t> flat = render({false, 0.5f, false, 8.0f});
    CHECK(differing(render({true, 1.0f, false, 8.0f}), flat) == 0);
}

TEST_CASE("bloom is a graphics setting: off by default, an intensity of 0.2, limited to 0 to 2, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.bloom);
    CHECK(defaults.graphics.bloomIntensity == 0.2f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.bloom = true;
    settings.graphics.bloomIntensity = 40.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.bloom);
    CHECK(engine->settings().graphics.bloomIntensity == maximumBloomIntensity);
    settings.graphics.bloomIntensity = -1.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.bloomIntensity == 0.0f);
}
