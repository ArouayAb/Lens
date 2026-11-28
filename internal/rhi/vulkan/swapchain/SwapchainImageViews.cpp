#include "rhi/vulkan/swapchain/SwapchainImageViews.hpp"

namespace Lens::Rhi::Vulkan {

    SwapchainImageViews::SwapchainImageViews(const Device& device, const Swapchain& swapchain) :
        device_(device.handle())
    {
        views_.reserve(swapchain.images().size());
        for (VkImage image : swapchain.images()) {
            VkImageViewCreateInfo createInfo{};
            createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            createInfo.image = image;
            createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            createInfo.format = swapchain.format();
            createInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            createInfo.subresourceRange.levelCount = 1;
            createInfo.subresourceRange.layerCount = 1;

            VkImageView view = VK_NULL_HANDLE;
            LENS_VK_CHECK(vkCreateImageView(device_, &createInfo, nullptr, &view));
            views_.push_back(view); // pushed one by one so the destructor frees the ones created so far on failure
        }
    }

    SwapchainImageViews::~SwapchainImageViews()
    {
        for (VkImageView view : views_) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }

} // Lens::Rhi::Vulkan
