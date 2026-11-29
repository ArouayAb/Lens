// Tests of the public API: point lights. A light shines on what is inside its radius and on nothing outside it, and that is looked at in the picture of a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 96;
    constexpr int height = 64;

    struct Lamp {
        Vec3 position;
        float radius;
    };

    // A floor seen from above and a dim sun, with these lamps. The floor is 20 by 20 metres; the camera is 6 metres above it.
    std::vector<uint8_t> renderLamps(const std::vector<Lamp>& lamps, float sunIntensity = 0.05f, bool lightCulling = true)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.environment = false;
        config.settings.graphics.lightCulling = lightCulling;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-10.0f, 0.0f, 10.0f}, normal, {0.0f, 1.0f}}, {{10.0f, 0.0f, 10.0f}, normal, {1.0f, 1.0f}}, {{10.0f, 0.0f, -10.0f}, normal, {1.0f, 0.0f}}, {{-10.0f, 0.0f, -10.0f}, normal, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(quad));
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, 6.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = sunIntensity});
        for (const Lamp& lamp : lamps) {
            const EntityId entity = scene.create("Lamp").setPointLight({.color = {1.0f, 0.6f, 0.2f}, .intensity = 40.0f, .radius = lamp.radius});
            scene.transform(entity).position = lamp.position;
        }
        return engine->renderToImage({width, height});
    }

    // One lamp `lightHeight` above the floor's middle (none when `radius` is 0).
    std::vector<uint8_t> render(float lightHeight, float radius)
    {
        return radius > 0.0f ? renderLamps({{{0.0f, lightHeight, 0.0f}, radius}}) : renderLamps({});
    }

    // The light an 8-bit sRGB value stands for.
    float linear(uint8_t value)
    {
        const float c = static_cast<float>(value) / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("a point light lights what is inside its radius, and nothing of what is outside it")
{
    const std::vector<uint8_t> dark = render(1.0f, 0.0f);
    if (dark.empty()) return; // no GPU
    // Inside: the floor is 1 metre under the light, in a radius of 4: the picture changes.
    CHECK(differing(render(1.0f, 4.0f), dark) > dark.size() / 20);
    // Outside: the floor is 5 metres under the light and the radius is 4 (and 2): the light reaches nothing, and the picture is the one without it, to the last bit.
    CHECK(differing(render(5.0f, 4.0f), dark) == 0);
    CHECK(differing(render(5.0f, 2.0f), dark) == 0);
}

TEST_CASE("a bigger radius lights more of the floor")
{
    const std::vector<uint8_t> dark = render(1.0f, 0.0f);
    if (dark.empty()) return; // no GPU
    const size_t small = differing(render(1.0f, 2.0f), dark);
    const size_t big = differing(render(1.0f, 6.0f), dark);
    CHECK(small > 0);
    CHECK(big > small);
}

TEST_CASE("many lights, each in the tiles it reaches, give the same picture as every pixel checking every light")
{
    // Twelve lamps over the floor that overlap their neighbours (well under the 32 that a tile can list). With light culling off every pixel checks all of them: that picture is what the
    // tiles must give. A lamp left out of the list of a tile it reaches would leave a dark patch.
    std::vector<Lamp> lamps;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 4; ++column) lamps.push_back({{-4.5f + 3.0f * static_cast<float>(column), 1.0f, -3.0f + 3.0f * static_cast<float>(row)}, 2.5f});
    }
    const std::vector<uint8_t> tiled = renderLamps(lamps, 0.05f, true);
    if (tiled.empty()) return; // no GPU
    const std::vector<uint8_t> everything = renderLamps(lamps, 0.05f, false);
    REQUIRE(tiled.size() == everything.size());
    CHECK(differing(tiled, everything) == 0);
    size_t lit = 0;
    for (size_t i = 0; i + 3 < tiled.size(); i += 4) lit += linear(tiled[i]) > 0.2f ? 1 : 0;
    CHECK(lit > tiled.size() / 4 / 10); // the lamps are really there
    // The same, with lamps in other places and sizes, because a wrong rectangle may hide in one arrangement.
    std::vector<Lamp> scattered;
    uint32_t state = 99;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < 28; ++i) scattered.push_back({{random(-7.0f, 7.0f), random(0.3f, 4.0f), random(-5.0f, 5.0f)}, random(0.8f, 4.5f)});
    CHECK(differing(renderLamps(scattered, 0.05f, true), renderLamps(scattered, 0.05f, false)) == 0);
}

TEST_CASE("more lights than the old limit of sixteen all shine")
{
    std::vector<Lamp> lamps;
    for (int i = 0; i < 40; ++i) lamps.push_back({{-4.8f + 0.25f * static_cast<float>(i), 1.0f, -2.0f + 0.1f * static_cast<float>(i % 10)}, 1.5f});
    const std::vector<uint8_t> all = renderLamps(lamps);
    if (all.empty()) return; // no GPU
    // The left end and the right end of the row are both lit: with sixteen lights the camera's nearest sixteen would have left one end dark.
    const auto brightness = [&](int column) {
        float sum = 0.0f;
        for (int row = 0; row < height; ++row) sum += linear(all[(static_cast<size_t>(row) * width + static_cast<size_t>(column)) * 4]);
        return sum;
    };
    const std::vector<uint8_t> none = renderLamps({});
    const auto dark = [&](int column) {
        float sum = 0.0f;
        for (int row = 0; row < height; ++row) sum += linear(none[(static_cast<size_t>(row) * width + static_cast<size_t>(column)) * 4]);
        return sum;
    };
    for (const int column : {8, 20, 48, 76, 88}) CHECK(brightness(column) > dark(column) * 1.5f + 0.5f);
}

TEST_CASE("a crowd of lights over one place never leaves out a light that is farther from the camera: the floor under it is lit")
{
    // Forty small lamps hang between the camera and one spot of the floor, so that they are all in the mask of the tile of that spot and all nearer to the camera than the lamp on the floor. A tile that
    // kept only the 32 nearest lights would cut that lamp, and which lamp is cut changes as the camera moves: lights would pop. The floor is dark except under the lamp.
    std::vector<Lamp> lamps;
    for (int i = 0; i < 40; ++i) lamps.push_back({{0.05f * static_cast<float>(i % 8) - 0.2f, 3.0f + 0.05f * static_cast<float>(i / 8), 0.05f * static_cast<float>(i % 5) - 0.1f}, 0.6f});
    lamps.push_back({{0.0f, 0.6f, 0.0f}, 2.5f}); // the lamp on the floor: the farthest of them all from the camera
    const std::vector<uint8_t> lit = renderLamps(lamps);
    if (lit.empty()) return; // no GPU
    const std::vector<uint8_t> dark = renderLamps({});
    const size_t centre = (static_cast<size_t>(height / 2) * width + static_cast<size_t>(width / 2)) * 4;
    CHECK(linear(lit[centre]) > linear(dark[centre]) * 1.5f + 0.05f);
    // And the picture is what checking every light at every pixel gives.
    CHECK(differing(lit, renderLamps(lamps, 0.05f, false)) == 0);
}

TEST_CASE("light culling is a graphics setting: on by default, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK(defaults.graphics.lightCulling);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    CHECK(settings.graphics.lightCulling);
    settings.graphics.lightCulling = false;
    CHECK(engine->applySettings(settings).applied);
    CHECK_FALSE(engine->settings().graphics.lightCulling);
}
