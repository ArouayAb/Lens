#pragma once

#include <vulkan/vulkan_core.h>
#include <array>
#include <vector>

namespace Lens::Rhi::Vulkan::utils {

    // Device extensions every GPU we accept must support.
    inline constexpr std::array<const char*, 1> deviceExtensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    // Extensions GLFW needs to create a surface (only when a window is used), plus debug utils in debug
    // builds and portability on macOS.
    [[nodiscard]] std::vector<const char*> getRequiredInstanceExtensions(bool withSurface);

    // Throws if the Vulkan loader does not offer one of the requested instance extensions.
    // Whether the Vulkan library offers this instance extension.
    [[nodiscard]] bool instanceExtensionAvailable(const char* name);

    void checkInstanceExtensions(const std::vector<const char*>& required);

    // The swapchain extension is only required when the device will present to a window.
    [[nodiscard]] bool supportsDeviceExtensions(VkPhysicalDevice device, bool needSwapchain);

} // Lens::Rhi::Vulkan::utils
