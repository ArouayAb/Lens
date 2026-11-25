#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Surface.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>
#include <lens/platform/Window.hpp>

namespace Lens::Rhi::Vulkan {

    // The queue of images that are shown on the window one after another.
    class Swapchain : Immovable {
    public:
        // Pass the previous swapchain when recreating (after a resize): the driver can reuse its resources.
        Swapchain(const Platform::Window& window, const Surface& surface, const Device& device,
                  VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE);
        ~Swapchain();

        [[nodiscard]] VkSwapchainKHR handle() const noexcept { return swapchain_; }
        [[nodiscard]] const std::vector<VkImage>& images() const noexcept { return images_; }
        [[nodiscard]] VkFormat format() const noexcept { return format_; }
        [[nodiscard]] VkExtent2D extent() const noexcept { return extent_; }
        [[nodiscard]] uint32_t imageCount() const noexcept { return static_cast<uint32_t>(images_.size()); }

    private:
        VkDevice device_;
        VkSwapchainKHR swapchain_{VK_NULL_HANDLE};
        std::vector<VkImage> images_;
        VkFormat format_{VK_FORMAT_UNDEFINED};
        VkExtent2D extent_{};
    };

} // Lens::Rhi::Vulkan
