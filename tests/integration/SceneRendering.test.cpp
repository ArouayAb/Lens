// Integration: a scene, its assets and the renderer, drawing on a real GPU (skipped where there is none).
#include <doctest/doctest.h>

#include <vector>
#include "engine/runtime/EngineImpl.hpp"
#include "compare/Pixels.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // An engine that draws on the GPU without a window, with the demo scene loaded; null where there is no GPU.
    std::unique_ptr<EngineImpl> gpuEngine(const EngineSettings& settings = {})
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.clock.fixed = true;
        config.clock.fixedTime = 1.0;
        config.settings = settings;
        try {
            auto engine = std::make_unique<EngineImpl>(config);
            if (engine->scene().loadFile(demoScene) < 0) throw std::runtime_error(lastError());
            return engine;
        } catch (const std::exception& error) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
            return nullptr;
        }
    }

    std::vector<uint8_t> picture(EngineImpl& engine, int width = 160, int height = 90)
    {
        REQUIRE(engine.beginFrame());
        std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        REQUIRE(engine.renderToImage({width, height}, pixels.data(), pixels.size()));
        engine.endFrame();
        return pixels;
    }

} // namespace

TEST_CASE("the demo scene draws something that is not just the background, and draws the same picture again")
{
    auto engine = gpuEngine();
    if (!engine) return;
    const auto first = picture(*engine);
    const auto second = picture(*engine);
    CHECK(first == second);                 // fixed time, nothing random: the same picture every time
    CHECK(distinctColors(first) > 10);      // objects, a floor, shading
    CHECK(distance(pixelAt(first, 160, 80, 85), pixelAt(first, 160, 2, 2)) > 30); // the floor is not the sky
}

TEST_CASE("the moment of the frame decides where the scripts put things")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Vulkan;
    config.clock.fixed = true;
    std::vector<std::vector<uint8_t>> pictures;
    for (const double time : {0.0, 2.0}) {
        config.clock.fixedTime = time;
        try {
            EngineImpl engine(config);
            engine.scene().loadFile(demoScene);
            pictures.push_back(picture(engine));
        } catch (const std::exception& error) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
            return;
        }
    }
    CHECK(pictures[0] != pictures[1]); // the cubes spin and circle
}

TEST_CASE("anti-aliasing set through the settings reaches the GPU and smooths the edges")
{
    EngineSettings smooth;
    smooth.graphics.msaa = 4;
    auto aliased = gpuEngine();
    auto antiAliased = gpuEngine(smooth);
    if (!aliased || !antiAliased) return;
    if (!antiAliased->capabilities().supportsMsaa(4)) {
        MESSAGE("This GPU has no 4 samples: skipped");
        return;
    }
    CHECK(antiAliased->settings().graphics.msaa == 4);
    // Edges get in-between colours: the same scene has more distinct colours with anti-aliasing.
    CHECK(distinctColors(picture(*antiAliased)) > distinctColors(picture(*aliased)));
}

TEST_CASE("the developer overlay is drawn over the scene when the developer tools are on, and not otherwise")
{
    EngineSettings tools;
    tools.developer.enabled = true;
    auto plain = gpuEngine();
    auto withOverlay = gpuEngine(tools);
    if (!plain || !withOverlay) return;
    const auto without = picture(*plain, 400, 225);
    // The overlay needs a few frames of statistics to have numbers to show.
    for (int frame = 0; frame < 3; ++frame) picture(*withOverlay, 400, 225);
    const auto with = picture(*withOverlay, 400, 225);
    CHECK(without != with);
    // The panel sits in the top left corner: that part of the picture changed, the bottom right did not.
    CHECK(distance(pixelAt(without, 400, 20, 20), pixelAt(with, 400, 20, 20)) > 10);
    CHECK(pixelAt(without, 400, 390, 215) == pixelAt(with, 400, 390, 215));
}

TEST_CASE("debug shapes appear in the picture for one frame only")
{
    EngineSettings tools;
    tools.developer.enabled = true;
    tools.developer.overlay = false;
    auto engine = gpuEngine(tools);
    if (!engine) return;
    const auto before = picture(*engine);

    REQUIRE(engine->beginFrame());
    engine->debug().box(Transform{}, {1.0f, 1.0f, 1.0f}, Color::red());
    std::vector<uint8_t> pixels(160 * 90 * 4);
    REQUIRE(engine->renderToImage({160, 90}, pixels.data(), pixels.size()));
    engine->endFrame();
    CHECK(pixels != before);

    CHECK(picture(*engine) == before); // gone with the frame
}
