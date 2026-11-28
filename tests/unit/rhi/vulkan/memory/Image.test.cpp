// Tests of Image: a 2D image in GPU memory with its view.
#include <doctest/doctest.h>

#include "rhi/vulkan/memory/Image.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("an image keeps its extent, format and aspect, and has a view")
{
    REQUIRE_GPU(gpu);
    ImageInfo info;
    info.extent = {64, 32};
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

    const Image image(gpu->allocator, gpu->device, info);
    CHECK(image.handle() != VK_NULL_HANDLE);
    CHECK(image.view() != VK_NULL_HANDLE);
    CHECK(image.format() == VK_FORMAT_R8G8B8A8_UNORM);
    CHECK(image.extent().width == 64);
    CHECK(image.extent().height == 32);
    CHECK(image.aspect() == VK_IMAGE_ASPECT_COLOR_BIT);
}

TEST_CASE("a depth image has the depth aspect")
{
    REQUIRE_GPU(gpu);
    ImageInfo info;
    info.extent = {16, 16};
    info.format = gpu->device.depthFormat();
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    info.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    const Image image(gpu->allocator, gpu->device, info);
    CHECK(image.aspect() == VK_IMAGE_ASPECT_DEPTH_BIT);
}

TEST_CASE("an image can have mip levels and several samples")
{
    REQUIRE_GPU(gpu);
    ImageInfo mips;
    mips.extent = {32, 32};
    mips.format = VK_FORMAT_R8G8B8A8_SRGB;
    mips.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    mips.mipLevels = 6;
    CHECK(Image(gpu->allocator, gpu->device, mips).view() != VK_NULL_HANDLE);

    if ((gpu->device.sampleCounts() & 4u) != 0) {
        ImageInfo multisampled;
        multisampled.extent = {32, 32};
        multisampled.format = VK_FORMAT_R8G8B8A8_SRGB;
        multisampled.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
        multisampled.samples = VK_SAMPLE_COUNT_4_BIT;
        CHECK(Image(gpu->allocator, gpu->device, multisampled).handle() != VK_NULL_HANDLE);
    }
}
