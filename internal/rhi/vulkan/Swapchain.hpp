#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <vector>
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/Surface.hpp"
#include "rhi/vulkan/VkUtils.hpp"
#include "rhi/Types.hpp"

namespace Lens::Rhi::Vulkan {

    // The queue of images that are shown on the window one after another.
    class Swapchain : Immovable {
    public:
        // Pass the previous swapchain when recreating (after a resize): the driver can reuse its resources.
        // windowSize is only used when the surface does not dictate a size itself.
        // `vsync` is the pacing wanted; a mode the surface does not offer becomes On (FIFO, always available).
        Swapchain(const Surface& surface, const Device& device, Rhi::Extent windowSize, Rhi::VsyncMode vsync,
                  VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE);
        ~Swapchain();

        [[nodiscard]] VkSwapchainKHR handle() const noexcept { return swapchain_; }
        [[nodiscard]] const std::vector<VkImage>& images() const noexcept { return images_; }
        [[nodiscard]] VkFormat format() const noexcept { return format_; }
        [[nodiscard]] VkExtent2D extent() const noexcept { return extent_; }
        // The pacing modes (VsyncMode bits) a surface offers: On always, Off if images can be shown immediately,
        // LowLatency if the surface has a mailbox mode.
        [[nodiscard]] static uint32_t supportedVsyncModes(const std::vector<VkPresentModeKHR>& presentModes);
        [[nodiscard]] uint32_t imageCount() const noexcept { return static_cast<uint32_t>(images_.size()); }

    private:
        VkDevice device_;
        VkSwapchainKHR swapchain_{VK_NULL_HANDLE};
        std::vector<VkImage> images_;
        VkFormat format_{VK_FORMAT_UNDEFINED};
        VkExtent2D extent_{};
    };

} // Lens::Rhi::Vulkan
