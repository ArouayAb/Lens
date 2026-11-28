// Tests of SwapchainSupportDetails: what a surface can show.
#include <doctest/doctest.h>

#include "rhi/vulkan/core/SwapchainSupportDetails.hpp"
#include "fixtures/WindowFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a surface offers formats and presentation modes, so it is adequate")
{
    REQUIRE_WINDOW_GPU(world);
    const SwapchainSupportDetails details = SwapchainSupportDetails::query(world->device->physical(), world->surface->handle());
    CHECK_FALSE(details.formats.empty());
    CHECK_FALSE(details.presentModes.empty());
    CHECK(details.adequate());
    CHECK(details.capabilities.minImageCount >= 1);
    // FIFO is the one mode every surface must offer.
    bool fifo = false;
    for (const VkPresentModeKHR mode : details.presentModes) fifo = fifo || mode == VK_PRESENT_MODE_FIFO_KHR;
    CHECK(fifo);
}

TEST_CASE("support with no formats or no modes is not adequate")
{
    SwapchainSupportDetails details;
    CHECK_FALSE(details.adequate());
    details.formats.push_back({VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR});
    CHECK_FALSE(details.adequate());
    details.presentModes.push_back(VK_PRESENT_MODE_FIFO_KHR);
    CHECK(details.adequate());
    details.formats.clear();
    CHECK_FALSE(details.adequate());
}
