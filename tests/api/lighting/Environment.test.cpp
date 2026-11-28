// Tests of the public API: environments, the sky around a scene. Opt-in: a scene has none until it sets one. What the sky does to a picture is
// checked in real pictures (they skip where there is no GPU).
#include <doctest/doctest.h>

#include <filesystem>
#include <lens/lens.hpp>
#include <vector>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int size = 64;

    // A scene with a camera at the origin looking along `forward`, drawn with plain light values (no curve) on a real GPU. `setup` makes the
    // environment and what else is in the scene. Empty without a GPU.
    template <typename Setup>
    std::vector<uint8_t> renderSeen(const Vec3& forward, bool environmentSetting, Setup setup)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.environment = environmentSetting;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const EntityId camera = scene.create("Camera").setCamera();
        const Vec3 up = std::abs(forward.y) > 0.9f ? Vec3{0.0f, 0.0f, -1.0f} : Vec3::unitY();
        scene.transform(camera).rotation = Quat::lookRotation(forward, up);
        scene.setActiveCamera(camera);
        setup(*engine);
        REQUIRE(engine->beginFrame());
        return engine->renderToImage({size, size});
    }

    SkyDesc flat(Color color)
    {
        SkyDesc sky;
        sky.zenith = sky.horizon = sky.ground = color;
        return sky;
    }

    Pixel middle(const std::vector<uint8_t>& image) { return pixelAt(image, size, size / 2, size / 2); }

    bool near(const Pixel& pixel, int r, int g, int b, int tolerance)
    {
        return std::abs(pixel.r - r) <= tolerance && std::abs(pixel.g - g) <= tolerance && std::abs(pixel.b - b) <= tolerance;
    }

} // namespace

TEST_CASE("a scene has no environment until it sets one, and an environment can be found by its name")
{
    Ptr<Engine> engine = makeNullEngine();
    CHECK_FALSE(engine->scene().environment().valid());
    const EnvironmentHandle sky = engine->assets().createSkyEnvironment({}, "evening");
    CHECK(sky.valid());
    CHECK(engine->assets().findEnvironment("evening") == sky);
    CHECK_FALSE(engine->assets().findEnvironment("nothing").valid());
    engine->scene().setEnvironment(sky);
    CHECK(engine->scene().environment() == sky);
    engine->scene().setEnvironment({});
    CHECK_FALSE(engine->scene().environment().valid());
}

TEST_CASE("an environment picture that is not there fails with a reason, and gives no handle")
{
    Ptr<Engine> engine = makeNullEngine();
    CHECK_FALSE(engine->assets().loadEnvironment("/nowhere/sky.hdr").valid());
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("the sky is the background, seen in the colour it has (a sky of one colour is that colour everywhere)")
{
    const auto picture = renderSeen({0.0f, 0.0f, -1.0f}, true, [](Engine& engine) {
        engine.scene().setEnvironment(engine.assets().createSkyEnvironment(flat({0.25f, 0.5f, 0.75f}), "flat"));
    });
    if (picture.empty()) return;
    // As 8-bit sRGB: 0.25 is 137, 0.5 is 188 and 0.75 is 224.
    CHECK(near(middle(picture), 137, 188, 224, 4));
    CHECK(near(pixelAt(picture, size, 2, 2), 137, 188, 224, 4));
    CHECK(near(pixelAt(picture, size, size - 3, size - 3), 137, 188, 224, 4));
}

TEST_CASE("without an environment, or with the setting off, the background is the plain colour")
{
    const auto none = renderSeen({0.0f, 0.0f, -1.0f}, true, [](Engine&) {});
    if (none.empty()) return;
    CHECK(middle(none).b < 70);

    const auto off = renderSeen({0.0f, 0.0f, -1.0f}, false, [](Engine& engine) {
        engine.scene().setEnvironment(engine.assets().createSkyEnvironment(flat({0.25f, 0.5f, 0.75f}), "flat"));
    });
    CHECK(near(middle(off), middle(none).r, middle(none).g, middle(none).b, 2));
}

TEST_CASE("looking up shows the top of the sky, at the horizon its edge and down the ground")
{
    SkyDesc sky;
    sky.zenith = {1.0f, 0.0f, 0.0f};
    sky.horizon = {0.0f, 1.0f, 0.0f};
    sky.ground = {0.0f, 0.0f, 1.0f};
    const auto setup = [&](Engine& engine) { engine.scene().setEnvironment(engine.assets().createSkyEnvironment(sky, "bands")); };

    const auto up = renderSeen({0.0f, 1.0f, 0.0f}, true, setup);
    if (up.empty()) return;
    CHECK(middle(up).r > 220);
    CHECK(middle(up).b < 40);
    const auto level = renderSeen({0.0f, 0.0f, -1.0f}, true, setup);
    CHECK(middle(level).g > 200);
    const auto down = renderSeen({0.0f, -1.0f, 0.0f}, true, setup);
    CHECK(middle(down).b > 220);
    CHECK(middle(down).r < 40);
}

TEST_CASE("a mirror of metal shows the sky: it is bright with the environment and dark without it")
{
    const auto scene = [](Engine& engine) {
        Scene& world = engine.scene();
        constexpr float half = 6.0f;
        const Vec3 normal{0.0f, 0.0f, 1.0f};
        MeshData quad;
        quad.vertices = {{{-half, -half, -4.0f}, normal, {0.0f, 1.0f}}, {{half, -half, -4.0f}, normal, {1.0f, 1.0f}},
                         {{half, half, -4.0f}, normal, {1.0f, 0.0f}}, {{-half, half, -4.0f}, normal, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        MaterialDesc metal;
        metal.metallic = 1.0f;
        metal.roughness = 0.1f;
        world.create("Mirror").setMesh(engine.assets().createMesh(quad), engine.assets().createMaterial(metal));
        world.setAmbient({0.03f, 0.03f, 0.03f});
        world.setEnvironment(engine.assets().createSkyEnvironment(flat({0.5f, 0.5f, 0.5f}), "grey"));
    };
    const auto with = renderSeen({0.0f, 0.0f, -1.0f}, true, scene);
    if (with.empty()) return;
    const auto without = renderSeen({0.0f, 0.0f, -1.0f}, false, scene);
    // The sky is 0.5 (188 as sRGB); the mirror shows most of it. Without the environment a metal only has the dull ambient colour to show.
    CHECK(middle(with).g > 120);
    CHECK(middle(with).g < 200);
    CHECK(middle(without).g < 60);
}

TEST_CASE("a picture of the sky in a Radiance file is seen in the direction it was made for")
{
    // Four pixels across, one row: red, green, blue, white. Uncompressed, so no run lengths: (r, g, b, e) with the light = byte * 2^(e - 136).
    std::string file = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 4\n";
    const auto pixel = [&](int r, int g, int b) {
        file += static_cast<char>(r);
        file += static_cast<char>(g);
        file += static_cast<char>(b);
        file += static_cast<char>(129); // 128 * 2^(129 - 136) * ... : 128 is 1.0
    };
    pixel(128, 0, 0);
    pixel(0, 128, 0);
    pixel(0, 0, 128);
    pixel(128, 128, 128);
    const auto path = writeTempFile("lens-test-sky.hdr", file);

    // The middle of the first pixel is at longitude -135 degrees: the direction (-1, 0, -1). The others follow at 90 degrees from each other.
    const Vec3 directions[4] = {{-1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 1.0f}};
    const int expected[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
    for (int i = 0; i < 4; ++i) {
        const auto picture = renderSeen(normalize(directions[i]), true, [&](Engine& engine) {
            const EnvironmentHandle sky = engine.assets().loadEnvironment(path.string().c_str());
            REQUIRE(sky.valid());
            engine.scene().setEnvironment(sky);
        });
        if (picture.empty()) break;
        CHECK_MESSAGE(near(middle(picture), expected[i][0], expected[i][1], expected[i][2], 25), "direction ", i); // (the pixel looks a little to the side of the middle: a bit of the next colour leaks in)
    }
    std::filesystem::remove(path);
}
