// Tests of the public API: particles drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <chrono>
#include <thread>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    // A camera looking at an emitter 8 metres ahead, with the sun off and nothing else in the scene: only particles show.
    struct Look {
        bool taa{false};  // temporal anti-aliasing on: the particles are drawn over the blend of frames, after it
        bool wall{false}; // a wall between the camera and the emitter
    };

    std::vector<uint8_t> render(const ParticleEmitter* emitter, int frames = 0, const Look& look = {})
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.taa = look.taa;
        config.clock.fixed = false; // particles need time to pass
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(50.0f), .nearPlane = 0.1f, .farPlane = 50.0f});
        scene.transform(camera).position = {0.0f, 1.0f, 8.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, -1.0f}, .intensity = 0.0f});
        if (look.wall) {
            MaterialDesc dark;
            dark.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
            dark.emissive = {0.1f, 0.1f, 0.1f, 1.0f};
            const EntityId wall = scene.create("Wall").setMesh(engine->assets().cube(), engine->assets().createMaterial(dark, "dark"));
            scene.transform(wall).position = {0.0f, 0.0f, 4.0f}; // between the camera, 8 metres from the emitter, and the emitter
            scene.transform(wall).scale = {30.0f, 30.0f, 0.5f};
        }
        if (emitter != nullptr) {
            const EntityId source = scene.create("Source").setParticleEmitter(*emitter);
            scene.transform(source).position = {0.0f, -1.0f, 0.0f};
        }
        for (int i = 0; i < frames; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (!engine->beginFrame()) break;
            engine->endFrame();
        }
        return engine->renderToImage({width, height});
    }

    long total(const std::vector<uint8_t>& picture)
    {
        long sum = 0;
        for (size_t i = 0; i + 3 < picture.size(); i += 4) sum += picture[i] + picture[i + 1] + picture[i + 2];
        return sum;
    }

} // namespace

TEST_CASE("particles are drawn into the picture once the frames have made some, and an emitter that is not emitting draws none")
{
    const std::vector<uint8_t> empty = render(nullptr);
    if (empty.empty()) return; // no GPU
    ParticleEmitter fire;
    fire.rate = 300.0f;
    fire.lifetimeMin = fire.lifetimeMax = 2.0f;
    fire.speedMin = 1.0f;
    fire.speedMax = 3.0f;
    fire.sizeStart = fire.sizeEnd = 0.4f;
    fire.colorStart = {2.0f, 1.0f, 0.3f, 1.0f};
    fire.colorEnd = fire.colorStart;
    const std::vector<uint8_t> lit = render(&fire, 20);
    CHECK(total(lit) > total(empty) + 5000); // the particles are there
    fire.emitting = false;
    CHECK(total(render(&fire, 20)) == total(empty)); // not emitting: none ever made
}

TEST_CASE("additive particles add light, so that two overlapping emitters are brighter than one, and alpha particles of opacity 0 are not seen")
{
    ParticleEmitter glow;
    glow.rate = 200.0f;
    glow.lifetimeMin = glow.lifetimeMax = 1.0f;
    glow.speedMin = glow.speedMax = 0.0f;
    glow.sizeStart = glow.sizeEnd = 1.0f;
    glow.colorStart = {0.4f, 0.4f, 0.4f, 1.0f};
    glow.colorEnd = glow.colorStart;
    const std::vector<uint8_t> empty = render(nullptr);
    if (empty.empty()) return; // no GPU
    const long one = total(render(&glow, 15)) - total(empty);
    glow.rate = 400.0f;
    const long more = total(render(&glow, 15)) - total(empty);
    CHECK(one > 1000);
    CHECK(more > one); // light adds up

    glow.blend = ParticleBlend::Alpha;
    glow.colorStart.a = glow.colorEnd.a = 0.0f;
    CHECK(total(render(&glow, 15)) == total(empty));
}

TEST_CASE("with temporal anti-aliasing the particles are drawn over its picture: they show, they are as bright as without it, and a wall in front of them hides them")
{
    ParticleEmitter glow;
    glow.rate = 300.0f;
    glow.lifetimeMin = glow.lifetimeMax = 1.0f;
    glow.speedMin = glow.speedMax = 0.0f;
    glow.sizeStart = glow.sizeEnd = 1.0f;
    glow.colorStart = {0.4f, 0.4f, 0.4f, 1.0f};
    glow.colorEnd = glow.colorStart;
    const std::vector<uint8_t> plain = render(nullptr, 0, {false, false});
    if (plain.empty()) return; // no GPU
    const long withoutTaa = total(render(&glow, 15, {false, false})) - total(plain);
    const long withTaa = total(render(&glow, 15, {true, false})) - total(render(nullptr, 0, {true, false}));
    CHECK(withTaa > 1000);
    CHECK(withTaa > withoutTaa * 6 / 10); // the same light, give or take what the particles were doing in the frames
    CHECK(withTaa < withoutTaa * 16 / 10);

    // Behind a wall they are tested against the depth image: the picture is the wall's.
    const long hidden = total(render(&glow, 15, {true, true})) - total(render(nullptr, 0, {true, true}));
    CHECK(std::abs(hidden) < withTaa / 20);
}

