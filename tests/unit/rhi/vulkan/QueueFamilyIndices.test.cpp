// Tests of QueueFamilyIndices: which queues of a GPU draw and which show pictures.
#include <doctest/doctest.h>

#include <vector>
#include "rhi/vulkan/QueueFamilyIndices.hpp"
#include "VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("without a surface the graphics family is found, and it also stands in for presenting")
{
    REQUIRE_GPU(gpu);
    const auto families = findQueueFamilies(gpu->device.physical(), VK_NULL_HANDLE);
    REQUIRE(families.has_value());

    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu->device.physical(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> properties(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu->device.physical(), &count, properties.data());
    REQUIRE(families->graphics < count);
    CHECK((properties[families->graphics].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0);
    CHECK(families->present == families->graphics); // nothing to present to: the same family is chosen
}

TEST_CASE("the device uses the families that were found")
{
    REQUIRE_GPU(gpu);
    const auto families = findQueueFamilies(gpu->device.physical(), VK_NULL_HANDLE);
    REQUIRE(families.has_value());
    CHECK(gpu->device.queueFamilies().graphics == families->graphics);
    CHECK(gpu->device.graphicsQueue() != VK_NULL_HANDLE);
    CHECK(gpu->device.presentQueue() != VK_NULL_HANDLE);
}
