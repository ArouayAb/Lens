// Tests of SsrPass: the reflections of the picture in itself, counted on the null backend (the picture is in tests/api/Reflections.test.cpp).
#include <doctest/doctest.h>

#include "engine/screenspace/SsrPass.hpp"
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

    const SsrPass::View view{1.7f, -3.0f, 20.0f, 1.0f};

} // namespace

TEST_CASE("nothing can be recorded or read before there is a source, and the image of the reflections is the size of the scene's")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    SsrPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, view), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    CHECK(pass.bytes() == 0);
    target->endFrame();

    const auto scene = image(device, 96, 54);
    const auto depth = image(device, 96, 54);
    const size_t textures = nullDevice.stats().renderTextures;
    pass.setSource(*scene, *depth);
    CHECK(nullDevice.stats().renderTextures == textures + 1);
    CHECK(pass.result().extent() == Rhi::Extent{96, 54});
    CHECK(pass.bytes() == 96ull * 54ull * 8ull);
    const auto bigger = image(device, 192, 108);
    pass.setSource(*bigger, *depth);
    CHECK(pass.result().extent() == Rhi::Extent{192, 108});
}

TEST_CASE("recording is one full-screen pass with one triangle and the numbers of the camera and the settings")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    SsrPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    const auto scene = image(device, 32, 32);
    const auto depth = image(device, 32, 32);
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
    CHECK(nullDevice.stats().renderTexturePasses - passes == 1);
    CHECK(nullDevice.stats().pushConstantBytes - pushed == 16);
    CHECK(nullDevice.stats().vertices >= 3);
    target->endFrame();
}
