// Tests of the presets: what each one turns on, and the choices of window and size.
#include <doctest/doctest.h>

#include "Presets.hpp"

using namespace Bench;

namespace {

    Lens::EngineSettings settingsFor(Preset preset, const char* resolution = "1080p", WindowChoice window = WindowChoice::Windowed, bool quick = false)
    {
        Options options;
        options.preset = preset;
        options.resolution = *findResolution(resolution);
        options.window = window;
        options.quick = quick;
        Lens::EngineSettings settings;
        applyPreset(settings, options);
        return settings;
    }

} // namespace

TEST_CASE("ultra turns on every feature of the engine at its best, and the physics at its steadiest on every thread")
{
    const Lens::EngineSettings s = settingsFor(Preset::Ultra);
    const Lens::GraphicsSettings& g = s.graphics;
    CHECK(g.msaa == 8);
    CHECK(g.shadows == Lens::ShadowQuality::High);
    CHECK(g.textureMipSkip == 0);
    CHECK(g.shadowCascades == Lens::maximumShadowCascades);
    CHECK(g.hdr);
    CHECK(g.environment);
    for (const bool on : {g.bloom, g.ssao, g.ssr, g.ssgi, g.taa, g.motionBlur, g.culling, g.instancing, g.lightCulling}) CHECK(on);
    CHECK(g.anisotropy == 16.0f);
    CHECK_FALSE(g.dof); // it blurred most of every picture
    CHECK(g.dofAperture == 3.0f);
    CHECK(s.physics.stepsPerSecond == 120);
    CHECK(s.physics.maxBodies == Lens::maximumBodyLimit);
    CHECK(s.performance.threads == 0); // the machine's own choice: every fast core
}

TEST_CASE("each lower preset turns things off, and low turns off the expensive ones")
{
    const Lens::GraphicsSettings high = settingsFor(Preset::High).graphics;
    const Lens::GraphicsSettings medium = settingsFor(Preset::Medium).graphics;
    const Lens::GraphicsSettings low = settingsFor(Preset::Low).graphics;
    CHECK(high.msaa == 4);
    CHECK(high.taa);
    CHECK_FALSE(high.ssgi);
    CHECK_FALSE(high.ssr);
    CHECK_FALSE(high.motionBlur);
    CHECK(medium.msaa == 2);
    CHECK_FALSE(medium.ssao);
    CHECK_FALSE(medium.taa);
    CHECK(medium.shadows == Lens::ShadowQuality::Low);
    CHECK(medium.bloom);
    CHECK(low.msaa == 1);
    CHECK(low.shadows == Lens::ShadowQuality::Off);
    CHECK(low.textureMipSkip == 2);
    CHECK(medium.textureMipSkip == 1);
    CHECK_FALSE(low.bloom);
    CHECK(settingsFor(Preset::Low).physics.stepsPerSecond == 60);
    CHECK(settingsFor(Preset::High).physics.stepsPerSecond == 120);
}

TEST_CASE("the resolution and the window mode are the choices, and the display never waits")
{
    for (const Resolution& resolution : resolutions) {
        const Lens::EngineSettings s = settingsFor(Preset::Ultra, resolution.name);
        CHECK(s.graphics.windowSize.width == resolution.width);
        CHECK(s.graphics.windowSize.height == resolution.height);
    }
    CHECK(settingsFor(Preset::Ultra, "1080p", WindowChoice::Windowed).graphics.windowMode == Lens::WindowMode::Windowed);
    CHECK(settingsFor(Preset::Ultra, "1080p", WindowChoice::Borderless).graphics.windowMode == Lens::WindowMode::Borderless);
    CHECK(settingsFor(Preset::Ultra, "1080p", WindowChoice::Fullscreen).graphics.windowMode == Lens::WindowMode::Fullscreen);
    CHECK(settingsFor(Preset::Low).graphics.vsync == Lens::VsyncMode::Off);
    CHECK(settingsFor(Preset::Ultra).graphics.vsync == Lens::VsyncMode::Off);
}

TEST_CASE("the profiler records and nothing else of the developer tools shows, and a quick run is silent")
{
    const Lens::EngineSettings s = settingsFor(Preset::Ultra);
    CHECK(s.developer.profiler);
    CHECK_FALSE(s.developer.overlay);
    CHECK(s.audio.master == 1.0f);
    CHECK(settingsFor(Preset::Ultra, "1080p", WindowChoice::Windowed, true).audio.master == 0.0f);
}

TEST_CASE("every preset gives settings that the engine accepts as they are")
{
    for (const Preset preset : {Preset::Low, Preset::Medium, Preset::High, Preset::Ultra}) {
        Lens::EngineConfig config;
        config.headless = true;
        config.device.backend = Lens::Backend::Null;
        config.settingsFile = "";
        Options options;
        options.preset = preset;
        applyPreset(config.settings, options);
        auto engine = Lens::Engine::create(config);
        REQUIRE(engine);
        CHECK(engine->settings().physics.stepsPerSecond == config.settings.physics.stepsPerSecond);
    }
}
