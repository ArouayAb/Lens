#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <vector>
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/Swapchain.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // An image view tells Vulkan how to interpret a swapchain image (2D, which pixel format).
    class SwapchainImageViews : Immovable {
    public:
        SwapchainImageViews(const Device& device, const Swapchain& swapchain);
        ~SwapchainImageViews();

        [[nodiscard]] const std::vector<VkImageView>& views() const noexcept { return views_; }

    private:
        VkDevice device_;
        std::vector<VkImageView> views_;
    };

} // Lens::Rhi::Vulkan
