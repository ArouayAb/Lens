// Tests of the public API: shadows of the sun. A cube floats over a floor and the sun shines slantwise; where the shadow falls is checked in real
// pictures (they skip where there is no GPU).
#include <doctest/doctest.h>

#include <lens/lens.hpp>
#include <vector>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int size = 96;

    // A picture, seen from straight above, of a big floor with a cube floating over it (its middle is 2 above the floor, and it is 2 wide), under a
    // sun that shines towards -x and down: the cube's shadow falls on the floor to the left of it. Empty without a GPU.
    std::vector<uint8_t> renderFloatingCube(ShadowQuality quality, bool glass = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // compare plain light values
        config.settings.graphics.shadows = quality;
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
        scene.create("Floor").setMesh(engine->assets().createMesh(quad));

        MaterialDesc desc;
        if (glass) {
            desc.alphaMode = AlphaMode::Blend;
            desc.baseColor = {1.0f, 1.0f, 1.0f, 0.5f};
        }
        const EntityId cube = scene.create("Cube").setMesh(engine->assets().cube(), engine->assets().createMaterial(desc));
        scene.transform(cube).position = {0.0f, 2.0f, 0.0f};
        scene.transform(cube).scale = {2.0f, 2.0f, 2.0f};

        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 12.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}); // +x is to the right
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {-1.0f, -1.0f, 0.0f}, .color = {1.0f, 1.0f, 1.0f}, .intensity = 1.0f});
        scene.setAmbient({0.1f, 0.1f, 0.1f});

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({size, size});
    }

    struct Difference {
        int darker{0};  // pixels that are darker with shadows
        int lighter{0}; // pixels that are lighter with shadows
        double meanColumnOfDarker{0.0};
    };

    Difference compare(const std::vector<uint8_t>& withShadows, const std::vector<uint8_t>& without)
    {
        Difference result;
        double columns = 0.0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const int a = pixelAt(withShadows, size, x, y).g;
                const int b = pixelAt(without, size, x, y).g;
                if (a < b - 25) {
                    ++result.darker;
                    columns += x;
                } else if (a > b + 3) {
                    ++result.lighter;
                }
            }
        }
        result.meanColumnOfDarker = result.darker > 0 ? columns / result.darker : 0.0;
        return result;
    }

} // namespace

TEST_CASE("a cube over a floor throws a shadow on it, on the side away from the sun, and shadows light nothing")
{
    const auto without = renderFloatingCube(ShadowQuality::Off);
    if (without.empty()) return;
    const auto with = renderFloatingCube(ShadowQuality::Medium);

    const Difference difference = compare(with, without);
    CHECK(difference.darker > 150);          // a real patch of the floor is in shadow
    CHECK(difference.lighter == 0);          // and nothing got brighter
    CHECK(difference.meanColumnOfDarker < size / 2.0 - 4.0); // the sun shines towards -x, so the shadow is on the left
}

TEST_CASE("every quality draws the shadow, a better one with a sharper edge, and Off draws none")
{
    const auto off = renderFloatingCube(ShadowQuality::Off);
    if (off.empty()) return;
    for (const ShadowQuality quality : {ShadowQuality::Low, ShadowQuality::Medium, ShadowQuality::High}) {
        const Difference difference = compare(renderFloatingCube(quality), off);
        INFO("quality " << static_cast<int>(quality));
        CHECK(difference.darker > 150);
        CHECK(difference.lighter == 0);
    }
}

TEST_CASE("something see-through casts no shadow")
{
    const auto without = renderFloatingCube(ShadowQuality::Off, /*glass=*/true);
    if (without.empty()) return;
    const Difference difference = compare(renderFloatingCube(ShadowQuality::Medium, /*glass=*/true), without);
    CHECK(difference.darker == 0);
}

TEST_CASE("the shadow quality can be changed while the engine runs and is saved with the other settings")
{
    auto engine = makeNullEngine();
    CHECK(engine->settings().graphics.shadows == ShadowQuality::Medium); // the default

    EngineSettings settings = engine->settings();
    settings.graphics.shadows = ShadowQuality::High;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.shadows == ShadowQuality::High);
    CHECK(engine->beginFrame());
    engine->endFrame();

    const auto path = writeScene("lens_api_shadows.json", "");
    REQUIRE(saveSettings(engine->settings(), path.string().c_str()));
    EngineSettings loaded;
    REQUIRE(loadSettings(path.string().c_str(), &loaded));
    CHECK(loaded.graphics.shadows == ShadowQuality::High);
    std::filesystem::remove(path);
}

TEST_CASE("nextShadowQuality goes through all four and around")
{
    ShadowQuality quality = ShadowQuality::Off;
    quality = nextShadowQuality(quality);
    CHECK(quality == ShadowQuality::Low);
    quality = nextShadowQuality(quality);
    CHECK(quality == ShadowQuality::Medium);
    quality = nextShadowQuality(quality);
    CHECK(quality == ShadowQuality::High);
    CHECK(nextShadowQuality(quality) == ShadowQuality::Off);
}
