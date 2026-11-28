// Tests of TaaPass: temporal anti-aliasing, counted on the null backend (the picture is in tests/api/TemporalAntiAliasing.test.cpp).
#include <doctest/doctest.h>

#include "engine/post/TaaPass.hpp"
#include "rhi/null/NullDevice.hpp"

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

    const TaaPass::View view{Mat4::identity(), 1.0f, -1.0f, 0.9f};

} // namespace

TEST_CASE("nothing can be recorded or read before there is a source, and the images are the size of the scene's")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    TaaPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, view), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    target->endFrame();

    const auto scene = image(device, 96, 54);
    const auto depth = depthImage(device, 96, 54);
    const size_t textures = nullDevice.stats().renderTextures;
    pass.setSource(*scene, *depth);
    CHECK(nullDevice.stats().renderTextures == textures + 2); // the result and the history
    CHECK(pass.result().extent() == Rhi::Extent{96, 54});
    CHECK(pass.bytes() == 2ull * 96ull * 54ull * 8ull);
}

TEST_CASE("recording is two full-screen passes: the blend with its matrix and numbers, and the copy to the history (and the first time a clear of the history)")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    TaaPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    const auto scene = image(device, 32, 32);
    const auto depth = depthImage(device, 32, 32);
    pass.setSource(*scene, *depth);
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*scene, {});
    commands->endRendering();
    commands->beginRendering(*depth, {});
    commands->endRendering();
    const size_t passes = nullDevice.stats().renderTexturePasses;
    const size_t pushed = nullDevice.stats().pushConstantBytes;
    pass.record(*commands, view);
    CHECK(nullDevice.stats().renderTexturePasses - passes == 3); // the history is cleared before it is first read
    CHECK(nullDevice.stats().pushConstantBytes - pushed == 80); // a matrix and four numbers
    pass.record(*commands, view);
    CHECK(nullDevice.stats().renderTexturePasses - passes == 5);
    pass.forgetHistory();
    pass.record(*commands, view);
    CHECK(nullDevice.stats().renderTexturePasses - passes == 8);
    target->endFrame();
}

TEST_CASE("a source made again starts a new history of the new size")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    TaaPass pass(device);
    const auto small = image(device, 16, 16);
    const auto big = image(device, 64, 32);
    const auto depthSmall = depthImage(device, 16, 16);
    const auto depthBig = depthImage(device, 64, 32);
    pass.setSource(*small, *depthSmall);
    CHECK(pass.result().extent() == Rhi::Extent{16, 16});
    pass.setSource(*big, *depthBig);
    CHECK(pass.result().extent() == Rhi::Extent{64, 32});
    CHECK(pass.bytes() == 2ull * 64ull * 32ull * 8ull);
}

// On a real GPU: a camera that moves while frames are blended. The picture after the move must be what a fresh picture from the same place is (within the soft edges), not a smear of where the camera was.
#include <cstdlib>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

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

        explicit GpuScene(std::unique_ptr<Rhi::Device> made, bool taa) : device(std::move(made))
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
            settings.taa = taa;
            renderer->setSettings(settings);
            scene->setAmbient({0.0f, 0.0f, 0.0f});
            MaterialDesc lamp;
            lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
            lamp.emissive = {0.9f, 0.9f, 0.9f, 1.0f};
            cube = scene->create("Cube").setMesh(assets->cube(), assets->createMaterial(lamp, "lamp"));
            scene->transform(cube).rotation = Quat::fromEuler(Angle::degrees(0.0f), Angle::degrees(0.0f), Angle::degrees(23.0f));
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

    size_t brightPixels(const std::vector<uint8_t>& pixels)
    {
        size_t count = 0;
        for (size_t i = 1; i < pixels.size(); i += 4) count += pixels[i] > 150 ? 1 : 0;
        return count;
    }

    size_t soft(const std::vector<uint8_t>& pixels)
    {
        size_t count = 0;
        for (size_t i = 1; i < pixels.size(); i += 4) count += pixels[i] > 70 && pixels[i] < 215 ? 1 : 0; // the background is about 40 and the lamp about 243
        return count;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int limit)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); i += 4) count += std::abs(static_cast<int>(a[i + 1]) - static_cast<int>(b[i + 1])) > limit ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("blended frames from a camera that moves are the picture from where it is, not a smear of where it was")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) {
        MESSAGE("No usable Vulkan GPU, test skipped");
        return;
    }
    GpuScene moving(std::move(device), true);
    std::vector<uint8_t> blended;
    constexpr float step = 0.03f; // about half a pixel of the picture at the cube's distance, each frame
    for (int i = 0; i < 24; ++i) blended = moving.frame(step * static_cast<float>(i));

    auto otherDevice = LensTest::makeVulkanDevice();
    REQUIRE(otherDevice);
    GpuScene fresh(std::move(otherDevice), false);
    const std::vector<uint8_t> truth = fresh.frame(step * 23.0f);
    const size_t area = brightPixels(truth);
    REQUIRE(area > 500);
    CHECK(std::abs(static_cast<long>(brightPixels(blended)) - static_cast<long>(area)) < static_cast<long>(area / 20));
    // Only the soft pixels of the edges may differ much: a smear along the movement would change a band as wide as the move (the cube moved 0.7 m, 28 pixels) on each side.
    CHECK(differing(blended, truth, 60) < area / 8);
    MESSAGE("soft pixels: blended ", soft(blended), ", fresh ", soft(truth));
    // The frames were blended where the camera was moved to: the edges are smooth, with more steps in between than one frame has.
    CHECK(soft(blended) > soft(truth) + 10);
}

TEST_CASE("blended frames of a cube that moves by itself are the picture from where it is, with no trail where it was")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) {
        MESSAGE("No usable Vulkan GPU, test skipped");
        return;
    }
    GpuScene moving(std::move(device), true);
    std::vector<uint8_t> blended;
    constexpr float step = 0.05f; // a little over half a pixel of the picture, each frame
    for (int i = 0; i < 24; ++i) blended = moving.frame(0.0f, step * static_cast<float>(i));

    // The same, with the cube standing at the place where the first one ended up, for as many frames: what the blend settles on.
    auto otherDevice = LensTest::makeVulkanDevice();
    REQUIRE(otherDevice);
    GpuScene settled(std::move(otherDevice), true);
    std::vector<uint8_t> truth;
    for (int i = 0; i < 24; ++i) truth = settled.frame(0.0f, step * 23.0f);
    const size_t area = brightPixels(truth);
    REQUIRE(area > 500);
    CHECK(std::abs(static_cast<long>(brightPixels(blended)) - static_cast<long>(area)) < static_cast<long>(area / 20));
    // A trail would add the area the cube left in the last frames (0.05 m a frame, about 2 pixels of the picture each, as pixels that are lit) to what the settled picture has: that is some hundreds of
    // pixels. With the velocity the history is taken from where the cube was, so the two pictures are the same but for the edges, which are still settling (the cube moved until the last frame).
    CHECK(differing(blended, truth, 40) < area / 25);
    MESSAGE("soft pixels: blended ", soft(blended), ", settled ", soft(truth), ", differing ", differing(blended, truth, 60), " of ", area);
}

