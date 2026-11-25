#pragma once

#include <vulkan/vulkan_core.h>
#include <functional>
#include "rhi/vulkan/Instance.hpp"
#include "rhi/vulkan/QueueFamilyIndices.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // The GPU we picked (physical device) and our connection to it (logical device and its queues).
    class Device : Immovable {
    public:
        // `surface` may be null for headless use: then no swapchain support is required.
        explicit Device(const Instance& instance, VkSurfaceKHR surface = VK_NULL_HANDLE);
        ~Device();

        [[nodiscard]] VkInstance instance() const noexcept { return instance_; }
        [[nodiscard]] VkPhysicalDevice physical() const noexcept { return physical_; }
        [[nodiscard]] VkDevice handle() const noexcept { return device_; }
        [[nodiscard]] VkQueue graphicsQueue() const noexcept { return graphicsQueue_; }
        [[nodiscard]] VkQueue presentQueue() const noexcept { return presentQueue_; }
        [[nodiscard]] const QueueFamilyIndices& queueFamilies() const noexcept { return families_; }
        [[nodiscard]] VkFormat depthFormat() const noexcept { return depthFormat_; }

        // The highest anisotropic filtering the GPU offers (1 if the feature is missing).
        [[nodiscard]] float maxSamplerAnisotropy() const noexcept { return maxSamplerAnisotropy_; }
        // A user-chosen limit below that (1 = off). Samplers are built with the lowest of the request, the GPU's limit
        // and this ceiling; VulkanDevice rebuilds the existing ones when it changes.
        [[nodiscard]] float anisotropyCeiling() const noexcept { return anisotropyCeiling_; }
        void setAnisotropyCeiling(float ceiling) noexcept { anisotropyCeiling_ = ceiling; }
        // The anti-aliasing levels both colour and depth images support, as bits: bit n is set if a count of n works (1, 2, 4, 8).
        [[nodiscard]] uint32_t sampleCounts() const;
        // Whether images of this format can be shrunk with a linear blit, which is how mip levels are generated.
        [[nodiscard]] bool canGenerateMipmaps(VkFormat format) const;

        void waitIdle() const;

        // Records commands with the callback, submits them and blocks until the GPU finished.
        // Meant for one-off work such as copying data into GPU-only memory.
        void immediateSubmit(const std::function<void(VkCommandBuffer)>& record) const;

    private:
        [[nodiscard]] bool isSuitable(VkPhysicalDevice candidate) const;
        void pickPhysicalDevice();
        void createLogicalDevice();

        VkInstance instance_;
        VkSurfaceKHR surface_;
        VkPhysicalDevice physical_{VK_NULL_HANDLE};
        VkDevice device_{VK_NULL_HANDLE};
        QueueFamilyIndices families_{};
        VkFormat depthFormat_{VK_FORMAT_D32_SFLOAT};
        float maxSamplerAnisotropy_{1.0f};
        float anisotropyCeiling_{16.0f};
        VkQueue graphicsQueue_{VK_NULL_HANDLE};
        VkQueue presentQueue_{VK_NULL_HANDLE};
        VkCommandPool transientPool_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
