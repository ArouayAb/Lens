// Tests of the public API: colour grading and the vignette. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    // A flat orange wall filling the picture, lit by the ambient light only.
    std::vector<uint8_t> render(const GraphicsSettings& look)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics = look;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({1.0f, 1.0f, 1.0f});
        MaterialDesc orange;
        orange.baseColor = {0.5f, 0.25f, 0.08f, 1.0f};
        const EntityId wall = scene.create("Wall").setMesh(engine->assets().cube(), engine->assets().createMaterial(orange, "orange"));
        scene.transform(wall).position = {0.0f, 0.0f, -3.0f};
        scene.transform(wall).scale = {40.0f, 40.0f, 1.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(40.0f), .nearPlane = 0.2f, .farPlane = 50.0f});
        scene.transform(camera).position = {0.0f, 0.0f, 3.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    int channel(const std::vector<uint8_t>& p, int x, int y, size_t c) { return p[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + c]; }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("each setting changes the picture, and a vignette radius with no strength changes nothing")
{
    const GraphicsSettings neutral;
    const std::vector<uint8_t> plain = render(neutral);
    if (plain.empty()) return; // no GPU
    for (const auto& change : std::vector<void (*)(GraphicsSettings&)>{
                 [](GraphicsSettings& g) { g.contrast = 1.5f; }, [](GraphicsSettings& g) { g.saturation = 0.0f; }, [](GraphicsSettings& g) { g.warmth = 0.8f; }, [](GraphicsSettings& g) { g.vignette = 0.7f; }}) {
        GraphicsSettings look = neutral;
        change(look);
        CHECK(differing(render(look), plain) > 1000);
    }
    GraphicsSettings noVignette = neutral;
    noVignette.vignetteRadius = 0.1f; // a radius without a strength is nothing
    CHECK(differing(render(noVignette), plain) == 0);
}

TEST_CASE("saturation 0 is grey, warmth moves red against blue, and the vignette darkens the corners and not the middle")
{
    GraphicsSettings look;
    const std::vector<uint8_t> plain = render(look);
    if (plain.empty()) return; // no GPU
    look.saturation = 0.0f;
    const std::vector<uint8_t> grey = render(look);
    CHECK(std::abs(channel(grey, 80, 45, 0) - channel(grey, 80, 45, 1)) <= 2);
    CHECK(std::abs(channel(grey, 80, 45, 1) - channel(grey, 80, 45, 2)) <= 2);
    CHECK(channel(plain, 80, 45, 0) - channel(plain, 80, 45, 2) > 40); // the wall was orange

    look = GraphicsSettings{};
    look.warmth = 1.0f;
    const std::vector<uint8_t> warm = render(look);
    CHECK(channel(warm, 80, 45, 0) > channel(plain, 80, 45, 0));
    CHECK(channel(warm, 80, 45, 2) < channel(plain, 80, 45, 2));

    look = GraphicsSettings{};
    look.vignette = 0.8f;
    const std::vector<uint8_t> dark = render(look);
    CHECK(channel(dark, 80, 45, 0) == channel(plain, 80, 45, 0)); // the middle
    CHECK(channel(dark, 1, 1, 0) < channel(plain, 1, 1, 0) / 2);  // a corner: 1 - 0.8 of the light left
    CHECK(channel(dark, 79, 1, 0) > channel(dark, 1, 1, 0));      // the middle of the top edge is darkened less than the corner
}

TEST_CASE("a larger vignette radius leaves more of the picture clear")
{
    GraphicsSettings look;
    look.vignette = 0.8f;
    look.vignetteRadius = 0.2f;
    const std::vector<uint8_t> early = render(look);
    if (early.empty()) return; // no GPU
    look.vignetteRadius = 0.9f;
    const std::vector<uint8_t> late = render(look);
    long earlyLight = 0, lateLight = 0;
    for (size_t i = 0; i + 3 < early.size(); i += 4) {
        earlyLight += early[i];
        lateLight += late[i];
    }
    CHECK(lateLight > earlyLight);
}

TEST_CASE("the look is made of graphics settings: neutral by default, limited to their ranges, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.contrast == 1.0f);
    CHECK(defaults.graphics.saturation == 1.0f);
    CHECK(defaults.graphics.warmth == 0.0f);
    CHECK(defaults.graphics.vignette == 0.0f);
    CHECK(defaults.graphics.vignetteRadius == 0.5f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.contrast = 9.0f;
    settings.graphics.saturation = 9.0f;
    settings.graphics.warmth = 9.0f;
    settings.graphics.vignette = 9.0f;
    settings.graphics.vignetteRadius = 9.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.contrast == maximumContrast);
    CHECK(engine->settings().graphics.saturation == maximumSaturation);
    CHECK(engine->settings().graphics.warmth == 1.0f);
    CHECK(engine->settings().graphics.vignette == 1.0f);
    CHECK(engine->settings().graphics.vignetteRadius == 1.0f);
    settings.graphics.contrast = 0.0f;
    settings.graphics.saturation = -1.0f;
    settings.graphics.warmth = -9.0f;
    settings.graphics.vignette = -1.0f;
    settings.graphics.vignetteRadius = -1.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.contrast == minimumContrast);
    CHECK(engine->settings().graphics.saturation == 0.0f);
    CHECK(engine->settings().graphics.warmth == -1.0f);
    CHECK(engine->settings().graphics.vignette == 0.0f);
    CHECK(engine->settings().graphics.vignetteRadius == 0.0f);
}
