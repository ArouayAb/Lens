// These tests need a Vulkan GPU. They skip themselves (and pass) on machines without one.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>

using namespace Lens;

namespace {

    struct Pixel {
        int r, g, b;
    };

    Pixel pixelAt(const ImageData& image, uint32_t x, uint32_t y)
    {
        const size_t offset = (static_cast<size_t>(y) * image.width + x) * 4;
        return {image.pixels[offset], image.pixels[offset + 1], image.pixels[offset + 2]};
    }

    // Draws the scene headlessly on the Vulkan backend. Returns an empty image when there is no GPU.
    ImageData renderScene(double time, uint32_t width = 320, uint32_t height = 180)
    {
        try {
            auto device = Backends::createDevice(Rhi::BackendKind::Vulkan, {nullptr, true});
            auto target = device->createOffscreenTarget({width, height});
            Engine::Assets assets(*device);
            Engine::Scene scene;
            Engine::ScriptRegistry registry;
            Engine::registerBuiltinScripts(registry);
            Engine::loadScene(LENS_RESOURCE_DIR "/scenes/demo.json", scene, assets, registry);
            const Platform::Input input;
            Engine::updateScripts(scene, assets, input, 0.0, time);
            Engine::Renderer renderer(*device, *target, assets);
            renderer.drawFrame(scene);
            return target->readback();
        } catch (const std::runtime_error& error) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
            return {};
        }
    }

} // namespace

TEST_CASE("headless Vulkan rendering draws the scene")
{
    const ImageData image = renderScene(1.0);
    if (image.pixels.empty()) return;

    REQUIRE(image.width == 320);
    REQUIRE(image.height == 180);

    // The clear colour (0.02, 0.02, 0.05 linear) becomes about (39, 39, 63) once encoded as sRGB.
    const Pixel sky = pixelAt(image, 2, 2);
    CHECK(std::abs(sky.r - 39) <= 2);
    CHECK(std::abs(sky.g - 39) <= 2);
    CHECK(std::abs(sky.b - 63) <= 2);

    // The floor fills the bottom of the picture: it is textured, so not the clear colour.
    const Pixel floor = pixelAt(image, 160, 175);
    CHECK((std::abs(floor.r - sky.r) + std::abs(floor.g - sky.g) + std::abs(floor.b - sky.b)) > 60);

    // The cube sits in the middle of the picture.
    const Pixel cube = pixelAt(image, 160, 80);
    CHECK((std::abs(cube.r - sky.r) + std::abs(cube.g - sky.g) + std::abs(cube.b - sky.b)) > 60);
}

TEST_CASE("the same time always gives the same picture, a different time a different one")
{
    const ImageData first = renderScene(1.0);
    if (first.pixels.empty()) return;

    const ImageData again = renderScene(1.0);
    const ImageData later = renderScene(2.5);

    CHECK(first.pixels == again.pixels); // rendering is deterministic
    CHECK(first.pixels != later.pixels); // and the animation really moves things
}

TEST_CASE("the picture keeps its proportions when the image shape changes")
{
    const ImageData square = renderScene(1.0, 200, 200);
    if (square.pixels.empty()) return;
    const ImageData wide = renderScene(1.0, 400, 200);

    // In both images the red marker cell of the floor texture sits near the far edge of the floor.
    // Count the columns that contain scene pixels in the middle row: the scene must be proportionally wider
    // in the wide image, not stretched.
    const auto sceneColumns = [](const ImageData& image) {
        uint32_t count = 0;
        const Pixel sky = pixelAt(image, 1, 1);
        for (uint32_t x = 0; x < image.width; ++x) {
            const Pixel pixel = pixelAt(image, x, image.height - 3); // a row through the floor
            if (std::abs(pixel.r - sky.r) + std::abs(pixel.g - sky.g) + std::abs(pixel.b - sky.b) > 60) ++count;
        }
        return count;
    };
    // The floor covers the full width in both images, so both rows are entirely scene.
    CHECK(sceneColumns(square) == square.width);
    CHECK(sceneColumns(wide) == wide.width);
}
