// Tests of the public API: HDR and tone mapping. The scene is drawn in light of any brightness; the exposure and the tone mapper decide what the
// picture shows. Written as a user would write them, with real pixels (they skip where there is no GPU).
#include <doctest/doctest.h>

#include <cmath>
#include <lens/lens.hpp>
#include <vector>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    // The middle of a picture of a square that gives off `light` by itself (an emissive material with no lights in the scene), made with these
    // graphics settings. The light is linear and can be far above 1. Empty without a GPU.
    std::vector<uint8_t> renderGlowingSquare(const Vec3& light, const GraphicsSettings& graphics)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics = graphics;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();

        constexpr float half = 20.0f;
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}},
                         {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        MaterialDesc desc;
        desc.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        desc.emissive = {light.x, light.y, light.z, 1.0f};
        scene.create("Square").setMesh(engine->assets().createMesh(quad), engine->assets().createMaterial(desc));

        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
        scene.setActiveCamera(camera);
        scene.setAmbient({0.0f, 0.0f, 0.0f});

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({64, 64});
    }

    // Linear light as the sRGB byte a picture stores.
    int srgbByte(float linear)
    {
        linear = std::min(std::max(linear, 0.0f), 1.0f);
        const float encoded = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
        return static_cast<int>(std::lround(encoded * 255.0f));
    }

    GraphicsSettings graphics(ToneMapper mapper, float exposure = 0.0f)
    {
        GraphicsSettings settings;
        settings.toneMapper = mapper;
        settings.exposure = exposure;
        return settings;
    }

} // namespace

TEST_CASE("by default the tone mapper is ACES and the exposure is zero")
{
    const GraphicsSettings defaults;
    CHECK(defaults.toneMapper == ToneMapper::Aces);
    CHECK(defaults.exposure == 0.0f);
}

TEST_CASE("without a curve light above 1 is cut off, and with one it keeps its colour")
{
    const Vec3 light{4.0f, 1.0f, 0.25f}; // an orange that is brighter than a screen can show
    const auto linear = renderGlowingSquare(light, graphics(ToneMapper::Linear));
    if (linear.empty()) return;
    CHECK(pixelAt(linear, 32, 32).r == 255);
    CHECK(pixelAt(linear, 32, 32).g == 255); // clipped: the orange has turned yellow
    CHECK(std::abs(pixelAt(linear, 32, 32).b - srgbByte(0.25f)) <= 3);

    for (const ToneMapper mapper : {ToneMapper::Aces, ToneMapper::Reinhard, ToneMapper::Neutral}) {
        const auto picture = renderGlowingSquare(light, graphics(mapper));
        const auto pixel = pixelAt(picture, 32, 32);
        INFO("mapper " << static_cast<int>(mapper));
        CHECK(pixel.r > pixel.g); // still orange: red over green over blue
        CHECK(pixel.g > pixel.b);
        CHECK(pixel.g < 250);     // green was not cut off
    }
}

TEST_CASE("exposure scales the light before the curve: one stop up doubles it, one down halves it")
{
    const Vec3 light{0.25f, 0.25f, 0.25f};
    const struct {
        float stops;
        float expected;
    } cases[] = {{-1.0f, 0.125f}, {0.0f, 0.25f}, {1.0f, 0.5f}, {2.0f, 1.0f}};
    for (const auto& c : cases) {
        const auto picture = renderGlowingSquare(light, graphics(ToneMapper::Linear, c.stops));
        if (picture.empty()) return;
        INFO(c.stops << " stops");
        CHECK(std::abs(pixelAt(picture, 32, 32).g - srgbByte(c.expected)) <= 3);
    }
}

TEST_CASE("the tone mapper that was asked for is the one that draws: ACES is darker than linear for middle light, Neutral keeps it nearer")
{
    const Vec3 light{0.5f, 0.5f, 0.5f};
    const auto linear = renderGlowingSquare(light, graphics(ToneMapper::Linear));
    if (linear.empty()) return;
    const auto aces = renderGlowingSquare(light, graphics(ToneMapper::Aces));
    const auto reinhard = renderGlowingSquare(light, graphics(ToneMapper::Reinhard));
    const auto neutral = renderGlowingSquare(light, graphics(ToneMapper::Neutral));
    CHECK(std::abs(pixelAt(linear, 32, 32).g - srgbByte(0.5f)) <= 3);
    CHECK(std::abs(pixelAt(aces, 32, 32).g - srgbByte(0.5f * (2.51f * 0.5f + 0.03f) / (0.5f * (2.43f * 0.5f + 0.59f) + 0.14f))) <= 3);
    CHECK(std::abs(pixelAt(reinhard, 32, 32).g - srgbByte(0.5f / 1.5f)) <= 3);
    CHECK(std::abs(pixelAt(neutral, 32, 32).g - srgbByte(0.46f)) <= 3); // the neutral curve only lowers the darks a little
}

TEST_CASE("with HDR off, light above 1 is cut off whatever the tone mapper and the exposure say")
{
    const Vec3 light{4.0f, 1.0f, 0.25f};
    GraphicsSettings off = graphics(ToneMapper::Aces, -2.0f); // a curve and an exposure that would change everything with HDR
    off.hdr = false;
    const auto picture = renderGlowingSquare(light, off);
    if (picture.empty()) return;
    CHECK(pixelAt(picture, 32, 32).r == 255);
    CHECK(pixelAt(picture, 32, 32).g == 255); // cut off at 1, as before HDR
    CHECK(std::abs(pixelAt(picture, 32, 32).b - srgbByte(0.25f)) <= 3);

    // The light that fits is the same with and without HDR.
    GraphicsSettings dim = graphics(ToneMapper::Linear);
    const auto withHdr = renderGlowingSquare({0.25f, 0.25f, 0.25f}, dim);
    dim.hdr = false;
    const auto withoutHdr = renderGlowingSquare({0.25f, 0.25f, 0.25f}, dim);
    CHECK(std::abs(pixelAt(withHdr, 32, 32).g - pixelAt(withoutHdr, 32, 32).g) <= 2);
}

TEST_CASE("HDR is on by default, and can be switched at run time and saved")
{
    CHECK(GraphicsSettings{}.hdr);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.hdr = false;
    CHECK(engine->applySettings(settings).applied);
    CHECK_FALSE(engine->settings().graphics.hdr);
    CHECK(engine->beginFrame());
    engine->endFrame(); // a frame is drawn with the 8-bit image

    const auto path = writeScene("lens_api_hdr_switch.json", "");
    REQUIRE(saveSettings(engine->settings(), path.string().c_str()));
    EngineSettings loaded;
    REQUIRE(loadSettings(path.string().c_str(), &loaded));
    CHECK_FALSE(loaded.graphics.hdr);
    std::filesystem::remove(path);
}

TEST_CASE("the exposure and the tone mapper can be changed while the engine runs, and are limited and saved like the other settings")
{
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.exposure = 2.5f;
    settings.graphics.toneMapper = ToneMapper::Neutral;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.exposure == 2.5f);
    CHECK(engine->settings().graphics.toneMapper == ToneMapper::Neutral);

    settings.graphics.exposure = 100.0f; // far beyond what makes sense
    const ApplyResult result = engine->applySettings(settings);
    CHECK(result.adjusted);
    CHECK(engine->settings().graphics.exposure == maximumExposure);
    settings.graphics.exposure = -100.0f;
    CHECK(engine->applySettings(settings).adjusted);
    CHECK(engine->settings().graphics.exposure == minimumExposure);

    // They go through the settings file.
    const auto path = writeScene("lens_api_hdr_settings.json", "");
    settings.graphics.exposure = -1.5f;
    settings.graphics.toneMapper = ToneMapper::Reinhard;
    REQUIRE(saveSettings(settings, path.string().c_str()));
    EngineSettings loaded;
    REQUIRE(loadSettings(path.string().c_str(), &loaded));
    CHECK(loaded.graphics.exposure == -1.5f);
    CHECK(loaded.graphics.toneMapper == ToneMapper::Reinhard);
    std::filesystem::remove(path);
}

TEST_CASE("nextToneMapper goes through all four and around")
{
    ToneMapper mapper = ToneMapper::Aces;
    mapper = nextToneMapper(mapper);
    CHECK(mapper == ToneMapper::Reinhard);
    mapper = nextToneMapper(mapper);
    CHECK(mapper == ToneMapper::Neutral);
    mapper = nextToneMapper(mapper);
    CHECK(mapper == ToneMapper::Linear);
    CHECK(nextToneMapper(mapper) == ToneMapper::Aces);
}
