// Tests of the public API: point lights. A light shines on what is inside its radius and on nothing outside it, and that is looked at in the picture of a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <vector>
#include <lens/lens.hpp>
#include "ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 96;
    constexpr int height = 64;

    // A floor seen from above and a dim sun, with a point light `height` above the floor's middle (none when `radius` is 0). The floor is 20 by 20 metres; the camera is 6 metres above it.
    std::vector<uint8_t> render(float lightHeight, float radius)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.environment = false;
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
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.05f});
        if (radius > 0.0f) {
            const EntityId lamp = scene.create("Lamp").setPointLight({.color = {1.0f, 0.6f, 0.2f}, .intensity = 40.0f, .radius = radius});
            scene.transform(lamp).position = {0.0f, lightHeight, 0.0f};
        }
        return engine->renderToImage({width, height});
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
