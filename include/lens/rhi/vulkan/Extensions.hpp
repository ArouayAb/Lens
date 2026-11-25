#pragma once

#include <vulkan/vulkan_core.h>
#include <array>
#include <vector>

namespace Lens::Rhi::Vulkan::utils {

    // Device extensions every GPU we accept must support.
    inline constexpr std::array<const char*, 1> deviceExtensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    // Extensions GLFW needs to create a surface, plus debug utils in debug builds and portability on macOS.
    [[nodiscard]] std::vector<const char*> getRequiredInstanceExtensions();

    // Throws if the Vulkan loader does not offer one of the requested instance extensions.
    void checkInstanceExtensions(const std::vector<const char*>& required);

    [[nodiscard]] bool supportsDeviceExtensions(VkPhysicalDevice device);

} // Lens::Rhi::Vulkan::utils
