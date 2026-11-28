// Tests of DofPass: the depth of field, counted on the null backend (the picture is in tests/api/DepthOfField.test.cpp).
#include <doctest/doctest.h>

#include "engine/post/DofPass.hpp"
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

    const DofPass::View view{10.0f, 2.8f, 12.0f};

} // namespace

TEST_CASE("the blur of a lens is the picture's height over twenty times the f-number, and a wider opening blurs more")
{
    CHECK(DofPass::strengthFor(2.8f, 720) == doctest::Approx(720.0f / 56.0f));
    CHECK(DofPass::strengthFor(1.4f, 720) == doctest::Approx(2.0f * DofPass::strengthFor(2.8f, 720)));
    CHECK(DofPass::strengthFor(2.8f, 1440) == doctest::Approx(2.0f * DofPass::strengthFor(2.8f, 720))); // a bigger picture has more pixels to blur by
    CHECK(DofPass::strengthFor(0.0f, 720) == DofPass::strengthFor(1.0f, 720)); // an opening that makes no sense is the widest
}

TEST_CASE("nothing can be recorded or read before there is a source, and the blurred image is the size of the scene's")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    DofPass pass(device);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, view, 16), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    target->endFrame();

    const auto scene = image(device, 96, 54);
    const auto depth = image(device, 96, 54);
    const size_t textures = nullDevice.stats().renderTextures;
    pass.setSource(*scene, *depth);
    CHECK(nullDevice.stats().renderTextures == textures + 1);
    CHECK(pass.result().extent() == Rhi::Extent{96, 54});
    CHECK(pass.bytes() == 96ull * 54ull * 8ull);
}

TEST_CASE("recording is one full-screen pass with the focus, the strength and the limit")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    DofPass pass(device);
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
    pass.record(*commands, view, 32);
    CHECK(nullDevice.stats().renderTexturePasses - passes == 1);
    CHECK(nullDevice.stats().pushConstantBytes - pushed == 16);
    target->endFrame();
}
