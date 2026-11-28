// Tests of SsgiPass: the global illumination's three passes, counted on the null backend, and on a real GPU a picture that shows the light that bounces (the pictures through the engine are in
// tests/api/GlobalIllumination.test.cpp).
#include <doctest/doctest.h>

#include "engine/screenspace/SsgiPass.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    std::unique_ptr<Rhi::RenderTexture> image(Rhi::Device& device, uint32_t width, uint32_t height, bool velocity = false)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {width, height};
        if (velocity) desc.extraColorFormats = {Rhi::Format::Rg16Float};
        return device.createRenderTexture(desc);
    }

    SsgiPass::View view(bool ready = true)
    {
        return {Mat4::identity(), 1.0f, -1.0f, 2.0f, 1.0f, 0.9f, 7, ready};
    }

} // namespace

TEST_CASE("the images are half the size of the picture, made once for a size, and nothing can be recorded or read before they exist")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    SsgiPass pass(device);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    const auto radiance = image(device, 64, 48);
    const auto depth = image(device, 64, 48, true);
    CHECK_THROWS_AS(pass.setSource(*radiance, *depth), std::logic_error); // no images yet
    const size_t textures = nullDevice.stats().renderTextures;
    CHECK(pass.adapt({64, 48}));
    CHECK(nullDevice.stats().renderTextures == textures + 3); // what the rays found, the blend with the history, the result
    CHECK_FALSE(pass.adapt({64, 48}));
    CHECK(pass.result().extent() == Rhi::Extent{32, 24});
    CHECK(pass.bytes() == 3ull * 32ull * 24ull * 8ull);
    CHECK(pass.adapt({1, 1})); // never an image of no size
    CHECK(pass.result().extent() == Rhi::Extent{1, 1});

    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    pass.adapt({64, 48});
    CHECK_THROWS_AS(pass.record(*commands, view()), std::logic_error); // no source yet
    target->endFrame();
}

TEST_CASE("a frame is the trace, the blend and the blur, each one triangle, and the first has the result cleared as well")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    SsgiPass pass(device);
    pass.adapt({64, 48});
    auto target = device.createOffscreenTarget({16, 16});
    const auto radiance = image(device, 64, 48);
    const auto depth = image(device, 64, 48, true);
    pass.setSource(*radiance, *depth);
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*radiance, {});
    commands->endRendering();
    commands->beginRendering(*depth, {});
    commands->endRendering();
    const size_t passes = nullDevice.stats().renderTexturePasses;
    const size_t draws = nullDevice.stats().unindexedDraws;
    const size_t pushed = nullDevice.stats().pushConstantBytes;
    pass.record(*commands, view());
    CHECK(nullDevice.stats().renderTexturePasses - passes == 4); // the result is cleared before it is first read as the history, then the three
    CHECK(nullDevice.stats().unindexedDraws - draws == 3);
    CHECK(nullDevice.stats().pushConstantBytes - pushed == 32 + 80); // the rays' numbers and the blend's matrix and numbers; the blur has none
    const size_t before = nullDevice.stats().renderTexturePasses;
    pass.record(*commands, view());
    CHECK(nullDevice.stats().renderTexturePasses - before == 3); // the next frame has the history already
    target->endFrame();
}

TEST_CASE("without the picture of the last frame only the result is cleared: no rays, and the result is black")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    SsgiPass pass(device);
    pass.adapt({64, 48});
    auto target = device.createOffscreenTarget({16, 16});
    const auto radiance = image(device, 64, 48); // never drawn into: reading it would be an error
    const auto depth = image(device, 64, 48, true);
    pass.setSource(*radiance, *depth);
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    const size_t passes = nullDevice.stats().renderTexturePasses;
    const size_t draws = nullDevice.stats().unindexedDraws;
    CHECK_NOTHROW(pass.record(*commands, view(false)));
    CHECK(nullDevice.stats().renderTexturePasses - passes == 1);
    CHECK(nullDevice.stats().unindexedDraws - draws == 0);
    target->endFrame();
}

TEST_CASE("the result is clear to the last bit, the alpha too, with no picture to read and over a picture of nothing but sky, on a real GPU")
{
    auto made = LensTest::makeVulkanDevice();
    if (!made) {
        MESSAGE("No usable Vulkan GPU, test skipped");
        return;
    }
    Rhi::Device& device = *made;
    SsgiPass pass(device);
    pass.adapt({32, 32});
    auto target = device.createOffscreenTarget({16, 16});
    const auto radiance = image(device, 32, 32);
    const auto depth = image(device, 32, 32, true); // cleared to 0: no surface anywhere, which is the sky
    pass.setSource(*radiance, *depth);
    const auto allZero = [&] {
        const std::vector<uint8_t> bytes = device.readRenderTexture(pass.result());
        REQUIRE(bytes.size() == 16u * 16u * 8u);
        for (const uint8_t byte : bytes) {
            if (byte != 0) return false;
        }
        return true;
    };
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*radiance, {{0.5f, 0.5f, 0.5f, 1.0f}, 1.0f}); // a bright picture, which must not leak into the result
    commands->endRendering();
    commands->beginRendering(*depth, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
    commands->endRendering();
    pass.record(*commands, view(false));
    target->endFrame();
    CHECK(allZero()); // no picture to read: nothing, and no ray met anything, so the probes keep all their light

    commands = target->beginFrame();
    pass.record(*commands, view(true));
    target->endFrame();
    CHECK(allZero()); // sky everywhere: no light and no hits
    commands = target->beginFrame();
    pass.record(*commands, view(true));
    target->endFrame();
    CHECK(allZero()); // and the history of nothing is nothing
}

