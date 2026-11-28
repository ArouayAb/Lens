// Tests of the public API: DebugDraw. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("debug drawing is part of the developer tools: off by default, on with them")
{
    auto off = makeNullEngine();
    CHECK_FALSE(off->debug().enabled());
    off->debug().line({0, 0, 0}, {1, 1, 1});                // allowed, and ignored
    off->debug().sphere({0, 0, 0}, 1.0f, Color::red());
    off->debug().axes(Transform{});
    off->debug().boxBetween({0, 0, 0}, {1, 1, 1});
    off->debug().point({0, 0, 0});

    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto on = Engine::create(config);
    CHECK(on->debug().enabled());
    CHECK(on->settings().developer.debugDraw);

    EngineSettings settings = on->settings();
    settings.developer.debugDraw = false;                    // the dev tools stay on, but not the debug shapes
    on->applySettings(settings);
    CHECK_FALSE(on->debug().enabled());
    settings.developer.debugDraw = true;
    settings.developer.enabled = false;                      // the master switch has the last word
    on->applySettings(settings);
    CHECK_FALSE(on->debug().enabled());
}

TEST_CASE("debug shapes can be drawn every frame without trouble")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.enabled = true;
    auto engine = Engine::create(config);
    for (int frame = 0; frame < 5; ++frame) {
        REQUIRE(engine->beginFrame());
        engine->debug().sphere({static_cast<float>(frame), 0.0f, 0.0f}, 1.0f, Color::yellow());
        engine->debug().axes(Transform{}, 2.0f);
        engine->endFrame();
    }
    CHECK(engine->frameCount() == 5);
}

TEST_CASE("a debug line shows in the picture, in its colour, only while the developer tools are on")
{
    const auto render = [](bool developerTools) -> std::vector<uint8_t> {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        config.settings.developer.enabled = developerTools;
        config.settings.developer.overlay = false; // the overlay panel would cover this small picture
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}); // looking straight down
        scene.setActiveCamera(camera);

        REQUIRE(engine->beginFrame());
        // A red line along x through the point below the camera (the centre of the picture), just above the (empty) floor.
        engine->debug().line({-3.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 0.0f}, Color::red());
        return engine->renderToImage({64, 64});
    };

    const auto with = render(true);
    if (with.empty()) return;
    const auto without = render(false);

    const auto redAt = [](const std::vector<uint8_t>& image, int x, int y) {
        const size_t offset = (static_cast<size_t>(y) * 64 + static_cast<size_t>(x)) * 4;
        return image[offset] > 200 && image[offset + 1] < 60 && image[offset + 2] < 60;
    };
    int redPixels = 0;
    for (int y = 30; y <= 33; ++y) {      // the line is about a pixel thick, near the middle row
        for (int x = 20; x <= 44; ++x) {
            if (redAt(with, x, y)) ++redPixels;
        }
    }
    CHECK(redPixels >= 15);               // a line across the middle of the picture
    for (int y = 30; y <= 33; ++y) CHECK_FALSE(redAt(with, 5, y)); // not at the edges of the picture: the line is only 6 units long

    int redWithout = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            if (redAt(without, x, y)) ++redWithout;
        }
    }
    CHECK(redWithout == 0);               // developer tools off: nothing is drawn
}
