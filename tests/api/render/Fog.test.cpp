// Tests of the public API: fog, the part of the scene. The part and the scene file, and the pictures on a real GPU (they skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("a scene has no fog until it is given some, and what is given is read back, changed and taken away")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    CHECK(scene.fog().density == 0.0f);
    Fog fog;
    fog.density = 0.02f;
    fog.start = 5.0f;
    fog.heightFalloff = 0.1f;
    fog.color = {0.5f, 0.6f, 0.7f};
    scene.setFog(fog);
    CHECK(scene.fog() == fog);
    fog.density = 0.0f;
    scene.setFog(fog);
    CHECK(scene.fog().density == 0.0f);
    CHECK(Fog{}.density == 0.0f);
}

TEST_CASE("a scene file can set the fog, and says what is wrong with one that is not right")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_fog.json", R"({ "fog": { "color": [0.4, 0.5, 0.6], "density": 0.03, "start": 8, "heightFalloff": 0.2 }, "entities": [] })");
    REQUIRE(engine->scene().loadFile(path.string().c_str()) == 0);
    std::filesystem::remove(path);
    const Fog fog = engine->scene().fog();
    CHECK(fog.density == 0.03f);
    CHECK(fog.start == 8.0f);
    CHECK(fog.heightFalloff == 0.2f);
    CHECK(fog.color.g == 0.5f);

    for (const char* bad : {R"("thick")", R"({ "density": -1 })", R"({ "start": "far" })", R"({ "heightFalloff": -0.5 })", R"({ "color": [1, 2] })"}) {
        const auto broken = writeScene("lens_api_fog_broken.json", std::string(R"({ "fog": )") + bad + R"(, "entities": [] })");
        INFO(bad);
        CHECK(engine->scene().loadFile(broken.string().c_str()) == -1);
        CHECK(std::string(lastError()).find("fog") != std::string::npos);
        std::filesystem::remove(broken);
    }
}

namespace {

    constexpr int width = 240;
    constexpr int height = 135;

    // Bright grey cubes in a row going away from the camera (3, 12 and 40 metres), the sky colour the same grey as the ambient light so only the fog changes them.
    std::vector<uint8_t> render(const Fog& fog, bool glass = false, bool particles = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.clock.fixed = !particles;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.9f, 0.9f, 0.9f});
        scene.setFog(fog);
        MaterialDesc grey;
        grey.baseColor = {0.5f, 0.5f, 0.5f, 1.0f};
        const MaterialHandle material = engine->assets().createMaterial(grey, "grey");
        MaterialDesc pane;
        pane.baseColor = {0.5f, 0.5f, 0.5f, 0.5f};
        pane.alphaMode = AlphaMode::Blend;
        const MaterialHandle paneMaterial = engine->assets().createMaterial(pane, "pane");
        const float distances[3] = {3.0f, 12.0f, 40.0f};
        const float xs[3] = {-1.6f, 0.0f, 2.2f};
        for (int i = 0; i < 3; ++i) {
            const EntityId cube = scene.create("Cube").setMesh(engine->assets().cube(), glass && i == 1 ? paneMaterial : material);
            scene.transform(cube).position = {xs[i] * (i == 0 ? 1.0f : distances[i] / 3.0f), 0.0f, -distances[i] + 6.0f - 1.0f};
            const float size = i == 0 ? 1.0f : distances[i] / 3.0f;
            scene.transform(cube).scale = {size, size, size};
        }
        if (particles) {
            ParticleEmitter fountain;
            fountain.rate = 200.0f;
            fountain.lifetimeMin = fountain.lifetimeMax = 2.0f;
            fountain.speedMin = fountain.speedMax = 0.0f;
            fountain.sizeStart = fountain.sizeEnd = 6.0f;
            fountain.colorStart = fountain.colorEnd = {1.0f, 1.0f, 1.0f, 0.5f};
            const EntityId source = scene.create("Source").setParticleEmitter(fountain);
            scene.transform(source).position = {0.0f, 3.0f, -34.0f};
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(40.0f), .nearPlane = 0.2f, .farPlane = 200.0f});
        scene.transform(camera).position = {0.0f, 0.0f, 6.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        if (particles) for (int i = 0; i < 20; ++i) { if (!engine->beginFrame()) break; engine->endFrame(); }
        return engine->renderToImage({width, height});
    }

    int green(const std::vector<uint8_t>& picture, int x, int y) { return picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1]; }
    int blue(const std::vector<uint8_t>& picture, int x, int y) { return picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 2]; }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

    // The middle of each cube on the screen (the near one is on the left, the far ones in the middle and on the right: they were placed to line up with the camera's view at their distance).
    int nearGreen(const std::vector<uint8_t>& p) { return green(p, width / 2 - 52, height / 2); }

} // namespace

TEST_CASE("fog takes the colour out of what is far and puts its own in, and leaves what is near as it is")
{
    const std::vector<uint8_t> clear = render(Fog{});
    if (clear.empty()) return; // no GPU
    Fog fog;
    fog.color = {0.0f, 0.0f, 1.0f}; // blue: easy to tell from the grey cubes
    fog.density = 0.02f;            // at 12 metres exp(-(0.24)^2) = 94 percent left; at 40 metres exp(-(0.8)^2) = 53 percent
    const std::vector<uint8_t> foggy = render(fog);
    // The middle of the picture goes through all of the cubes: the farthest is what is in the middle of the frame behind the others? They do not overlap, so find each by its place.
    int bluest = 0;
    for (int x = 0; x < width; ++x) bluest = std::max(bluest, blue(foggy, x, height / 2) - green(foggy, x, height / 2));
    CHECK(bluest > 30); // somewhere the grey has turned blue: the far cube
    CHECK(nearGreen(foggy) >= nearGreen(clear) - 4); // the near cube (3 metres: 99.9 percent of its own colour) is as it was
    CHECK(differing(foggy, clear) > 1000);
}

TEST_CASE("no density is no fog whatever the colour, and the same picture with fog that starts beyond everything")
{
    const std::vector<uint8_t> clear = render(Fog{});
    if (clear.empty()) return; // no GPU
    Fog none;
    none.color = {1.0f, 0.0f, 0.0f};
    CHECK(differing(render(none), clear) == 0);
    Fog late;
    late.density = 0.5f;
    late.start = 500.0f; // nothing is that far
    CHECK(differing(render(late), clear) == 0);
}

TEST_CASE("more density is more fog, and a height falloff leaves the high things clearer than the low ones")
{
    const std::vector<uint8_t> clear = render(Fog{});
    if (clear.empty()) return; // no GPU
    const auto lost = [&](const std::vector<uint8_t>& picture) {
        long total = 0;
        for (size_t i = 0; i + 3 < clear.size(); i += 4) total += std::abs(static_cast<int>(clear[i + 2]) - static_cast<int>(picture[i + 2]));
        return total;
    };
    Fog thin;
    thin.color = {0.0f, 0.0f, 1.0f};
    thin.density = 0.01f;
    Fog thick = thin;
    thick.density = 0.04f;
    CHECK(lost(render(thick)) > lost(render(thin)));
    // The far cubes are tall, so the middle of the way to them is well above the ground: a falloff thins the fog there, and the same fog with a falloff takes less colour out.
    Fog falling = thin;
    falling.heightFalloff = 0.3f;
    const long thinLost = lost(render(thin));
    CHECK(lost(render(falling)) < thinLost);
    CHECK(lost(render(falling)) > 0);
}

TEST_CASE("glass and particles are fogged too: they fade into it")
{
    Fog fog;
    fog.color = {0.0f, 0.0f, 1.0f};
    fog.density = 0.03f;
    const std::vector<uint8_t> clear = render(Fog{}, true);
    if (clear.empty()) return; // no GPU
    CHECK(differing(render(fog, true), clear) > 500);
    const std::vector<uint8_t> particlesClear = render(Fog{}, false, true);
    const std::vector<uint8_t> particlesFoggy = render(fog, false, true);
    CHECK(differing(particlesFoggy, particlesClear) > 500);
}
