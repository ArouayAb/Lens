// Tests of the public API: Engine. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <unistd.h>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("the engine is created and released through the library")
{
    auto engine = makeNullEngine();
    REQUIRE(engine.get() != nullptr);
    CHECK(engine->backend() == Backend::Null);
    CHECK(engine->window() == nullptr); // headless: no window
    engine.reset();
    CHECK(engine.get() == nullptr);
}

TEST_CASE("a null title falls back to the default")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.window.title = nullptr;
    CHECK_NOTHROW(static_cast<void>(Engine::create(config)));
}

TEST_CASE("headless rendering with the null backend returns the clear colour")
{
    auto engine = makeNullEngine();
    REQUIRE(engine->scene().loadFile(demoScene) == 5);

    const std::vector<uint8_t> pixels = engine->renderToImage({64, 36});
    REQUIRE(pixels.size() == 64u * 36u * 4u);
    CHECK(pixels[0] == 5);
    CHECK(pixels[3] == 255);
}

TEST_CASE("headless Vulkan rendering draws the scene")
{
    const auto image = renderDemo(1.0);
    if (image.empty()) return;
    REQUIRE(image.size() == 320u * 180u * 4u);

    // The clear colour (0.02, 0.02, 0.05 linear) becomes about (39, 39, 63) once encoded as sRGB.
    const Pixel sky = pixelAt(image, 320, 2, 2);
    CHECK(std::abs(sky.r - 39) <= 2);
    CHECK(std::abs(sky.g - 39) <= 2);
    CHECK(std::abs(sky.b - 63) <= 2);

    CHECK(distance(pixelAt(image, 320, 160, 175), sky) > 60); // the floor
    CHECK(distance(pixelAt(image, 320, 160, 80), sky) > 60);  // the cube
}

TEST_CASE("the same time always gives the same picture, a different time a different one")
{
    const auto first = renderDemo(1.0);
    if (first.empty()) return;
    CHECK(first == renderDemo(1.0));  // rendering is deterministic
    CHECK(first != renderDemo(2.5));  // and the animation really moves things
}

TEST_CASE("the picture keeps its proportions when the image shape changes")
{
    const auto square = renderDemo(1.0, 200, 200);
    if (square.empty()) return;
    const auto wide = renderDemo(1.0, 400, 200);

    const auto sceneColumns = [](const std::vector<uint8_t>& image, int width, int height) {
        int count = 0;
        const Pixel sky = pixelAt(image, width, 1, 1);
        for (int x = 0; x < width; ++x) {
            if (distance(pixelAt(image, width, x, height - 3), sky) > 60) ++count; // a row through the floor
        }
        return count;
    };
    CHECK(sceneColumns(square, 200, 200) == 200); // the floor covers the full width in both
    CHECK(sceneColumns(wide, 400, 200) == 400);
}

TEST_CASE("a game can declare its controls, also with nothing to show them in")
{
    auto engine = makeNullEngine();
    const ControlHint hints[] = {{"W A S D", "move"}, {"Space", "jump"}};
    engine->setControlHints(hints);                 // the array form
    engine->setControlHints(hints, 2);              // the pointer form
    engine->setControlHints(nullptr, 0);            // an empty list
    const ControlHint odd[] = {{nullptr, nullptr}}; // missing text is tolerated
    engine->setControlHints(odd);

    EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    CHECK(engine->applySettings(settings).applied); // a headless engine has no title bar, and nothing breaks
}

TEST_CASE("a default engine configuration has no inspection server, and an engine made with a socket runs whether or not the build has the server")
{
    const EngineConfig plain;
    CHECK(plain.inspect.socket == nullptr);
    CHECK_FALSE(plain.inspect.waitAtStart);

    // In a build with the server the socket is made and removed with the engine; in one without (the release build) the setting is ignored with a note. Either way the engine works.
    const std::string path = (std::filesystem::path("/tmp") / ("lens-api-" + std::to_string(::getpid()) + ".sock")).string();
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.inspect.socket = path.c_str();
    {
        Ptr<Engine> engine = Engine::create(config);
        REQUIRE(engine.get() != nullptr);
        CHECK(engine->beginFrame());
        engine->endFrame();
        CHECK(engine->frameCount() == 1);
    }
    CHECK_FALSE(std::filesystem::exists(path)); // nothing is left behind
}
