// Tests of VulkanOffscreenTarget: drawing into an image that is never shown, for screenshots and tests.
#include <doctest/doctest.h>

#include "rhi/vulkan/VulkanOffscreenTarget.hpp"
#include "VulkanFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

namespace {

    // Clears the target to a colour and returns the pixel in the middle.
    std::array<uint8_t, 4> clearedMiddle(VulkanOffscreenTarget& target, const std::array<float, 4>& color)
    {
        CommandList* commands = target.beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering({color, 1.0f});
        commands->endRendering();
        target.endFrame();
        const ImageData image = target.readback();
        const size_t offset = (static_cast<size_t>(image.height / 2) * image.width + image.width / 2) * 4;
        return {image.pixels[offset], image.pixels[offset + 1], image.pixels[offset + 2], image.pixels[offset + 3]};
    }

} // namespace

TEST_CASE("an offscreen target knows its size and formats, and has two frames in flight")
{
    REQUIRE_GPU(gpu);
    const VulkanOffscreenTarget target(gpu->device, gpu->allocator, {40, 20});
    CHECK(target.extent() == Extent{40, 20});
    CHECK(target.colorFormat() == Format::Rgba8Srgb);
    CHECK(target.depthFormat() == Format::Depth32Float);
    CHECK(target.framesInFlight() == 2);
    CHECK(target.frameIndex() == 0);
    CHECK(target.samples() == 1);
    CHECK(target.gpuTimings().empty()); // nothing has finished yet
}

TEST_CASE("an offscreen target needs a size")
{
    REQUIRE_GPU(gpu);
    CHECK_THROWS_AS(VulkanOffscreenTarget(gpu->device, gpu->allocator, {0, 10}), std::invalid_argument);
    CHECK_THROWS_AS(VulkanOffscreenTarget(gpu->device, gpu->allocator, {10, 0}), std::invalid_argument);
}

TEST_CASE("what is cleared to is what is read back, as sRGB bytes")
{
    REQUIRE_GPU(gpu);
    VulkanOffscreenTarget target(gpu->device, gpu->allocator, {16, 16});
    // 0.5 in linear light is 188 as sRGB.
    const auto pixel = clearedMiddle(target, {0.5f, 0.0f, 1.0f, 1.0f});
    CHECK(std::abs(pixel[0] - 188) <= 2);
    CHECK(pixel[1] == 0);
    CHECK(pixel[2] == 255);
    CHECK(pixel[3] == 255);
}

TEST_CASE("the frame index alternates between the frames in flight")
{
    REQUIRE_GPU(gpu);
    VulkanOffscreenTarget target(gpu->device, gpu->allocator, {8, 8});
    for (uint32_t frame = 0; frame < 5; ++frame) {
        CHECK(target.frameIndex() == frame % 2);
        CommandList* commands = target.beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering({{0, 0, 0, 1}, 1.0f});
        commands->endRendering();
        target.endFrame();
    }
}

TEST_CASE("misusing the frames is reported: no second begin, no readback before a frame, endFrame without a frame is ignored")
{
    REQUIRE_GPU(gpu);
    VulkanOffscreenTarget target(gpu->device, gpu->allocator, {8, 8});
    CHECK_THROWS_WITH_AS(static_cast<void>(target.readback()), doctest::Contains("endFrame"), std::logic_error);
    CHECK_NOTHROW(target.endFrame()); // no frame is open: nothing to submit

    REQUIRE(target.beginFrame() != nullptr);
    CHECK_THROWS_WITH_AS(static_cast<void>(target.beginFrame()), doctest::Contains("twice"), std::logic_error);
    CHECK_THROWS_AS(static_cast<void>(target.readback()), std::logic_error); // the frame is still open
    target.endFrame();
}

TEST_CASE("an anti-aliased target resolves to the same picture")
{
    REQUIRE_GPU(gpu);
    if ((gpu->device.sampleCounts() & 4u) == 0) {
        MESSAGE("This GPU has no 4 samples: skipped");
        return;
    }
    VulkanOffscreenTarget target(gpu->device, gpu->allocator, {16, 16}, 4);
    CHECK(target.samples() == 4);
    const auto pixel = clearedMiddle(target, {0.0f, 1.0f, 0.0f, 1.0f});
    CHECK(pixel[0] == 0);
    CHECK(pixel[1] == 255);
}
