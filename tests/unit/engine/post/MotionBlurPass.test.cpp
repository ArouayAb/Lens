// Tests of MotionBlurPass: counted on the null backend, and on a real GPU a picture from a camera that moves.
#include <doctest/doctest.h>

#include <cstdlib>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/post/MotionBlurPass.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    std::unique_ptr<Rhi::RenderTexture> image(Rhi::Device& device, uint32_t width, uint32_t height)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {width, height};
        return device.createRenderTexture(desc);
    }

    // The depth image of the depth pass has the velocity as its second image.
    std::unique_ptr<Rhi::RenderTexture> depthImage(Rhi::Device& device, uint32_t width, uint32_t height)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {width, height};
        desc.extraColorFormats = {Rhi::Format::Rg16Float};
        return device.createRenderTexture(desc);
    }

    const MotionBlurPass::View view{Mat4::identity(), 1.0f, -1.0f, 0.5f, 24.0f};

} // namespace

TEST_CASE("motion blur cannot record or give its result before it has a source, and its image is the size of the source")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    MotionBlurPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, view), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    target->endFrame();

    const auto source = image(device, 96, 54);
    const auto depth = depthImage(device, 96, 54);
    const size_t textures = nullDevice.stats().renderTextures;
    pass.setSource(*source, *depth);
    CHECK(nullDevice.stats().renderTextures == textures + 1);
    CHECK(pass.result().extent() == Rhi::Extent{96, 54});
    CHECK(pass.bytes() == 96ull * 54ull * 8ull);
}

TEST_CASE("motion blur is one full-screen pass with a matrix and four numbers")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    MotionBlurPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    const auto source = image(device, 32, 32);
    const auto depth = depthImage(device, 32, 32);
    pass.setSource(*source, *depth);
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*source, {});
    commands->endRendering();
    commands->beginRendering(*depth, {});
    commands->endRendering();
    const size_t passes = nullDevice.stats().renderTexturePasses;
    const size_t pushed = nullDevice.stats().pushConstantBytes;
    pass.record(*commands, view);
    CHECK(nullDevice.stats().renderTexturePasses - passes == 1);
    CHECK(nullDevice.stats().pushConstantBytes - pushed == 80);
    target->endFrame();
}

namespace {

    struct GpuScene {
        std::unique_ptr<Rhi::Device> device;
        std::unique_ptr<Rhi::OffscreenTarget> target;
        std::unique_ptr<AssetsImpl> assets;
        EntityTypeRegistry registry;
        std::unique_ptr<SceneImpl> scene;
        std::unique_ptr<Renderer> renderer;
        EntityId camera;
        EntityId cube;

        GpuScene(std::unique_ptr<Rhi::Device> made, bool motionBlur) : device(std::move(made))
        {
            target = device->createOffscreenTarget({160, 90});
            assets = std::make_unique<AssetsImpl>(*device);
            scene = std::make_unique<SceneImpl>(*assets, registry);
            renderer = std::make_unique<Renderer>(*device, *target, *assets);
            RenderSettings settings = renderer->settings();
            settings.samples = 1;
            settings.toneMapper = ToneMapper::Linear;
            settings.shadows = ShadowQuality::Off;
            settings.environmentLighting = false;
            settings.motionBlur = motionBlur;
            settings.motionBlurStrength = 1.0f;
            renderer->setSettings(settings);
            scene->setAmbient({0.0f, 0.0f, 0.0f});
            MaterialDesc lamp;
            lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
            lamp.emissive = {0.9f, 0.9f, 0.9f, 1.0f};
            cube = scene->create("Cube").setMesh(assets->cube(), assets->createMaterial(lamp, "lamp"));
            scene->transform(cube).scale = {2.0f, 2.0f, 2.0f};
            camera = scene->create("Camera").setCamera({.fovY = Angle::degrees(40.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
            scene->setActiveCamera(camera);
            scene->create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        }

        // A frame with the camera at `cameraX` and the cube at `cubeX`.
        std::vector<uint8_t> frame(float cameraX, float cubeX = 0.0f)
        {
            scene->transform(cube).position = {cubeX, 0.0f, 0.0f};
            scene->transform(camera).position = {cameraX, 0.0f, 6.0f};
            renderer->drawFrame(*scene);
            return target->readback().pixels;
        }
    };

    // The pixels that are neither dark (the background is about 40) nor bright (the lamp about 243): the soft part of the edges.
    size_t soft(const std::vector<uint8_t>& pixels)
    {
        size_t count = 0;
        for (size_t i = 1; i < pixels.size(); i += 4) count += pixels[i] > 70 && pixels[i] < 215 ? 1 : 0;
        return count;
    }

    std::vector<uint8_t> afterFrames(bool motionBlur, float step)
    {
        auto device = LensTest::makeVulkanDevice();
        if (!device) return {};
        GpuScene scene(std::move(device), motionBlur);
        std::vector<uint8_t> last;
        for (int i = 0; i < 4; ++i) last = scene.frame(step * static_cast<float>(i));
        return last;
    }

} // namespace

namespace {

    // A camera that stands still and a cube that moves 0.3 m a frame.
    std::vector<uint8_t> afterFramesOfMovingCube(bool motionBlur)
    {
        auto device = LensTest::makeVulkanDevice();
        if (!device) return {};
        GpuScene scene(std::move(device), motionBlur);
        std::vector<uint8_t> last;
        for (int i = 0; i < 4; ++i) last = scene.frame(0.0f, 0.3f * static_cast<float>(i));
        return last;
    }

} // namespace

TEST_CASE("a cube that moves by itself is smeared along its movement, though the camera stands still")
{
    const std::vector<uint8_t> sharp = afterFramesOfMovingCube(false);
    if (sharp.empty()) return;
    const std::vector<uint8_t> blurred = afterFramesOfMovingCube(true);
    MESSAGE("soft pixels: sharp ", soft(sharp), ", blurred ", soft(blurred));
    CHECK(soft(blurred) > soft(sharp) + 20);
}

TEST_CASE("a camera that moves smears the edges along its movement, and one that stands still changes nothing")
{
    const std::vector<uint8_t> sharp = afterFrames(false, 0.3f);
    if (sharp.empty()) {
        MESSAGE("No usable Vulkan GPU, test skipped");
        return;
    }
    const std::vector<uint8_t> blurred = afterFrames(true, 0.3f);
    MESSAGE("soft pixels: sharp ", soft(sharp), ", blurred ", soft(blurred));
    CHECK(soft(blurred) > soft(sharp) + 20);
    // Standing still: not a bit of difference.
    CHECK(afterFrames(false, 0.0f) == afterFrames(true, 0.0f));
}
