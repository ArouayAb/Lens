// Tests of the public API: temporal anti-aliasing. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    struct Options {
        bool taa{true};
        int frames{12};
    };

    // A bright cube turned a little on a dark ground, not anti-aliased by the multisampling: its slanted edges are steps from dark to bright, and only a blend of shifted frames makes the steps in between.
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
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.0f, 0.0f, 0.0f});
        MaterialDesc lamp;
        lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        lamp.emissive = {0.9f, 0.9f, 0.9f, 1.0f};
        const EntityId cube = scene.create("Cube").setMesh(engine->assets().cube(), engine->assets().createMaterial(lamp, "lamp"));
        scene.transform(cube).rotation = Quat::fromEuler(Angle::degrees(0.0f), Angle::degrees(0.0f), Angle::degrees(23.0f));
        scene.transform(cube).scale = {2.0f, 2.0f, 2.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(40.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
        scene.transform(camera).position = {0.0f, 0.0f, 6.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        std::vector<uint8_t> picture;
        for (int i = 0; i < options.frames; ++i) {
            picture = engine->renderToImage({width, height});
        }
        return picture;
    }

    int green(const std::vector<uint8_t>& picture, int x, int y) { return picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1]; }

    // The pixels that are neither dark nor bright: the soft part of the edges.
    int inBetween(const std::vector<uint8_t>& picture)
    {
        int count = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const int value = green(picture, x, y);
                if (value > 70 && value < 215) ++count; // the background is about 40 and the lamp about 243
            }
        return count;
    }

    int bright(const std::vector<uint8_t>& picture)
    {
        int count = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) count += green(picture, x, y) > 150 ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("blended frames give the slanted edges steps in between, which one frame does not have")
{
    const std::vector<uint8_t> plain = render({false, 12});
    if (plain.empty()) return; // no GPU
    const std::vector<uint8_t> blended = render({true, 12});
    CHECK(inBetween(blended) > inBetween(plain) + 10);
}

TEST_CASE("it does not change how much is drawn: the bright area is the same within the edges")
{
    const std::vector<uint8_t> plain = render({false, 12});
    if (plain.empty()) return;
    const std::vector<uint8_t> blended = render({true, 12});
    const int a = bright(plain);
    const int b = bright(blended);
    CHECK(a > 500);
    CHECK(std::abs(a - b) < a / 10);
}

TEST_CASE("temporal anti-aliasing is a graphics setting: off by default, history 0.9, limited to its range, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.taa);
    CHECK(defaults.graphics.taaHistory == 0.9f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.taa = true;
    settings.graphics.taaHistory = 5.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.taa);
    CHECK(engine->settings().graphics.taaHistory == maximumTaaHistory);
    settings.graphics.taaHistory = 0.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.taaHistory == minimumTaaHistory);
}

TEST_CASE("motion blur is a graphics setting: off by default, half the movement, limited to its range, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.motionBlur);
    CHECK(defaults.graphics.motionBlurStrength == 0.5f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.motionBlur = true;
    settings.graphics.motionBlurStrength = 5.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.motionBlur);
    CHECK(engine->settings().graphics.motionBlurStrength == maximumMotionBlurStrength);
    settings.graphics.motionBlurStrength = 0.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.motionBlurStrength == minimumMotionBlurStrength);
}
