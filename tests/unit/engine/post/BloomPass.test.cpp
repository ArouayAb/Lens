// Tests of BloomPass: the glow of light that is brighter than white. On the null backend the passes and images are counted; on a real GPU a picture shows what glows and what does not.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "engine/post/BloomPass.hpp"
#include "engine/post/ToneMapPass.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    std::unique_ptr<Rhi::RenderTexture> sceneImage(Rhi::Device& device, uint32_t width, uint32_t height)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {width, height};
        return device.createRenderTexture(desc);
    }

} // namespace

TEST_CASE("the chain has a level for each halving down to a few pixels, never more than six, and at least one")
{
    CHECK(BloomPass::levelsFor({1920, 1080}) == 6);
    CHECK(BloomPass::levelsFor({1280, 720}) == 6);
    CHECK(BloomPass::levelsFor({640, 360}) == 5);  // 180, 90, 45, 22, 11
    CHECK(BloomPass::levelsFor({256, 256}) == 5);  // 128, 64, 32, 16, 8
    CHECK(BloomPass::levelsFor({64, 48}) == 2);    // 24, 12
    CHECK(BloomPass::levelsFor({32, 32}) == 2);    // 16, 8
    CHECK(BloomPass::levelsFor({16, 16}) == 1);    // 8
    CHECK(BloomPass::levelsFor({8, 8}) == 1);      // 4: a level, though a small one
    CHECK(BloomPass::levelsFor({2, 2}) == 1);
    CHECK(BloomPass::levelsFor({1, 100}) == 0);    // too thin to halve
    CHECK(BloomPass::levelsFor({0, 0}) == 0);
}

TEST_CASE("the pass cannot record or give its result before it has a source, and a source too small for a level is refused")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    BloomPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    const auto thin = sceneImage(device, 1, 64);
    CHECK_THROWS_AS(pass.setSource(*thin), std::invalid_argument);
    CHECK(pass.levels() == 0);
    target->endFrame();
}

TEST_CASE("a source of 256 by 256 makes five levels, and recording is two passes for each but one, and the result is half the size of the source")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    BloomPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    const auto scene = sceneImage(device, 256, 256);
    const size_t texturesBefore = nullDevice.stats().renderTextures;
    pass.setSource(*scene);
    CHECK(pass.levels() == 5);
    CHECK(nullDevice.stats().renderTextures - texturesBefore == 5 + 4); // five on the way down, four on the way up (the smallest has none)
    CHECK(pass.result().extent() == Rhi::Extent{128, 128});

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*scene, {});
    commands->endRendering();
    const size_t passesBefore = nullDevice.stats().renderPasses;
    const size_t drawsBefore = nullDevice.stats().draws;
    pass.record(*commands);
    CHECK(nullDevice.stats().renderPasses - passesBefore == 5 + 4);
    CHECK(nullDevice.stats().draws - drawsBefore == 5 + 4);
    CHECK(nullDevice.stats().regions >= 1);
    target->endFrame();
}

TEST_CASE("a source that is only one level has the glow of that level as its result, and a new source makes the chain again")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    BloomPass pass(device);
    const auto small = sceneImage(device, 16, 16);
    pass.setSource(*small);
    CHECK(pass.levels() == 1);
    CHECK(pass.result().extent() == Rhi::Extent{8, 8});

    const auto big = sceneImage(device, 512, 288);
    const size_t texturesBefore = nullDevice.stats().renderTextures;
    pass.setSource(*big);
    CHECK(pass.levels() == 5);
    CHECK(pass.result().extent() == Rhi::Extent{256, 144});
    CHECK(nullDevice.stats().renderTextures - texturesBefore == 5 + 4);
}

TEST_CASE("on a real GPU light above the threshold glows into its surroundings, and light below it does not")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({64, 64});
    const auto scene = sceneImage(*device, 64, 64);
    BloomPass bloom(*device);
    bloom.setSource(*scene);
    ToneMapPass tone(*device, *target);
    tone.setSource(*scene);
    tone.setBloom(bloom.result());

    // The scene is one colour over the whole image. The tone mapping is the linear curve at an exposure of -4 stops, so that what is added is not cut off at white: the picture shows
    // (scene + glow * intensity) / 16.
    const auto picture = [&](float light, float intensity) {
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering(*scene, {{light, light, light, 1.0f}, 1.0f});
        commands->endRendering();
        bloom.record(*commands);
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        tone.draw(*commands, -4.0f, ToneMapper::Linear, intensity);
        commands->endRendering();
        target->endFrame();
        const ImageData image = target->readback();
        return image.pixels[(32 * image.width + 32) * 4 + 1];
    };

    // Below the threshold (1) less the knee (0.5): nothing glows, whatever the intensity.
    CHECK(picture(0.4f, 1.0f) == picture(0.4f, 0.0f));
    // Above it: the glow is added, and more of it with more intensity.
    const uint8_t none = picture(1.2f, 0.0f);
    const uint8_t some = picture(1.2f, 0.5f);
    const uint8_t most = picture(1.2f, 1.0f);
    CHECK(some > none + 8);
    CHECK(most > some + 8);
}
