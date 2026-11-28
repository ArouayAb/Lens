// Tests of Device: the GPU Lens picked and its logical device.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include "rhi/vulkan/commands/CommandBuffers.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a device has its handles, a graphics queue and a depth format the GPU can use")
{
    REQUIRE_GPU(gpu);
    const Device& device = gpu->device;
    CHECK(device.instance() == gpu->instance.handle());
    CHECK(device.physical() != VK_NULL_HANDLE);
    CHECK(device.handle() != VK_NULL_HANDLE);
    CHECK(device.graphicsQueue() != VK_NULL_HANDLE);

    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(device.physical(), device.depthFormat(), &properties);
    CHECK((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0);
}

TEST_CASE("the anisotropy the GPU offers is at least one, and the ceiling can be lowered and raised")
{
    REQUIRE_GPU(gpu);
    Device& device = gpu->device;
    CHECK(device.maxSamplerAnisotropy() >= 1.0f);
    CHECK(device.anisotropyCeiling() == 16.0f); // the default: not a limit of its own
    device.setAnisotropyCeiling(4.0f);
    CHECK(device.anisotropyCeiling() == 4.0f);
    device.setAnisotropyCeiling(16.0f);
    CHECK(device.anisotropyCeiling() == 16.0f);
}

TEST_CASE("every GPU does one sample, and the counts are flags of the counts themselves")
{
    REQUIRE_GPU(gpu);
    const uint32_t counts = gpu->device.sampleCounts();
    CHECK((counts & 1u) != 0);
    CHECK((counts & ~(1u | 2u | 4u | 8u)) == 0); // nothing but 1, 2, 4 and 8
}

TEST_CASE("mip levels can be generated for a colour format, and not for no format")
{
    REQUIRE_GPU(gpu);
    CHECK(gpu->device.canGenerateMipmaps(VK_FORMAT_R8G8B8A8_SRGB));
    CHECK_FALSE(gpu->device.canGenerateMipmaps(VK_FORMAT_UNDEFINED));
}

TEST_CASE("timestamps are either available with a period, or not available at all")
{
    REQUIRE_GPU(gpu);
    if (gpu->device.timestampValidBits() == 0) {
        MESSAGE("This GPU cannot take timestamps on the graphics queue");
        return;
    }
    CHECK(gpu->device.timestampValidBits() <= 64);
    CHECK(gpu->device.timestampPeriod() > 0.0f);
}

TEST_CASE("immediateSubmit runs the recording once and returns when the GPU is done")
{
    REQUIRE_GPU(gpu);
    int recorded = 0;
    gpu->device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
        CHECK(commandBuffer != VK_NULL_HANDLE);
        ++recorded;
    });
    CHECK(recorded == 1);
    gpu->device.immediateSubmit([&](VkCommandBuffer) { ++recorded; });
    CHECK(recorded == 2); // the pool is reused
}

TEST_CASE("an error while recording is passed on and leaves the device usable")
{
    REQUIRE_GPU(gpu);
    CHECK_THROWS_AS(gpu->device.immediateSubmit([](VkCommandBuffer) { throw std::runtime_error("recording failed"); }), std::runtime_error);
    int recorded = 0;
    CHECK_NOTHROW(gpu->device.immediateSubmit([&](VkCommandBuffer) { ++recorded; }));
    CHECK(recorded == 1);
}

TEST_CASE("regions can be named inside a command buffer, whether or not the debug utilities are there")
{
    REQUIRE_GPU(gpu);
    const CommandBuffers buffers(gpu->device, 1);
    const VkCommandBuffer commandBuffer = buffers.begin(0);
    CHECK_NOTHROW(gpu->device.beginLabel(commandBuffer, "A region"));
    CHECK_NOTHROW(gpu->device.endLabel(commandBuffer));
    buffers.end(0);
    gpu->device.waitIdle();
}

TEST_CASE("waiting for the device to be idle returns")
{
    REQUIRE_GPU(gpu);
    CHECK_NOTHROW(gpu->device.waitIdle());
}
