#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include "rhi/vulkan/Instance.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // The part of a window Vulkan can present images to.
    class Surface : Immovable {
    public:
        // `nativeWindow` is the window's GLFWwindow* (see Rhi::NativeWindow).
        Surface(void* nativeWindow, const Instance& instance);
        ~Surface();

        [[nodiscard]] VkSurfaceKHR handle() const noexcept { return surface_; }

    private:
        VkInstance instance_;
        VkSurfaceKHR surface_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
