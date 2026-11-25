// Tests of SwapchainImageViews: how Vulkan reads the images of a swapchain.
#include <doctest/doctest.h>

#include "rhi/vulkan/Swapchain.hpp"
#include "rhi/vulkan/SwapchainImageViews.hpp"
#include "WindowFixture.hpp"

using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("there is one view for every image of the swapchain")
{
    REQUIRE_WINDOW_GPU(world);
    const Swapchain swapchain(*world->surface, *world->device, {320, 200}, VsyncMode::On);
    const SwapchainImageViews views(*world->device, swapchain);
    REQUIRE(views.views().size() == swapchain.imageCount());
    for (const VkImageView view : views.views()) CHECK(view != VK_NULL_HANDLE);
}
