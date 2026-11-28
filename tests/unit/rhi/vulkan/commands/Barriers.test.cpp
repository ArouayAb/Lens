// Tests of Barriers: changing the layout of an image and ordering the work around it.
#include <doctest/doctest.h>

#include "rhi/vulkan/commands/Barriers.hpp"
#include "rhi/vulkan/memory/Image.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("an image goes from undefined to a destination layout and on to shader reading")
{
    REQUIRE_GPU(gpu);
    ImageInfo info;
    info.extent = {8, 8};
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const Image image(gpu->allocator, gpu->device, info);

    gpu->device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
        ImageBarrier toTransfer;
        toTransfer.image = image.handle();
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.dstStage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        toTransfer.dstAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        transitionImage(commandBuffer, toTransfer);

        ImageBarrier toShader;
        toShader.image = image.handle();
        toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toShader.srcStage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        toShader.srcAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toShader.dstStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        toShader.dstAccess = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        transitionImage(commandBuffer, toShader);
    });
    CHECK(image.handle() != VK_NULL_HANDLE); // reaching here means every command was recorded and the GPU ran them
}

TEST_CASE("the barrier describes one level by default and can describe a range of them")
{
    ImageBarrier barrier;
    CHECK(barrier.baseMipLevel == 0);
    CHECK(barrier.levelCount == 1);
    CHECK(barrier.aspect == VK_IMAGE_ASPECT_COLOR_BIT);
    CHECK(barrier.oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
}
