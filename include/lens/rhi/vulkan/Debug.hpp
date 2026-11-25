#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include <lens/rhi/vulkan/Instance.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // Routes the validation layer's messages to stderr. Does nothing in Release builds.
    class Debug : Immovable {
    public:
        explicit Debug(const Instance& instance);
        ~Debug();

        [[nodiscard]] static bool checkValidationLayerSupport();
        static void fillMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createInfo);
        [[nodiscard]] static const std::vector<const char*>& validationLayers();

    private:
        static VKAPI_ATTR VkBool32 VKAPI_CALL callback(
                VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                VkDebugUtilsMessageTypeFlagsEXT type,
                const VkDebugUtilsMessengerCallbackDataEXT* data,
                void* userData);

        VkInstance instance_;
        VkDebugUtilsMessengerEXT messenger_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
