#include "rhi/vulkan/core/Device.hpp"

#include <cstring>
#include <set>
#include <stdexcept>
#include <vector>
#include "rhi/vulkan/core/Extensions.hpp"
#include "rhi/vulkan/core/SwapchainSupportDetails.hpp"

namespace Lens::Rhi::Vulkan {

    Device::Device(const Instance& instance, VkSurfaceKHR surface) :
        instance_(instance.handle()),
        surface_(surface)
    {
        pickPhysicalDevice();
        createLogicalDevice();

        if (instance.debugUtilsEnabled()) {
            beginLabel_ = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance_, "vkCmdBeginDebugUtilsLabelEXT"));
            endLabel_ = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetInstanceProcAddr(instance_, "vkCmdEndDebugUtilsLabelEXT"));
        }

        // Can the graphics queue write timestamps, and how long is a tick?
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physical_, &properties);
        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical_, &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physical_, &familyCount, families.data());
        if (families_.graphics < familyCount) {
            timestampValidBits_ = families[families_.graphics].timestampValidBits;
        }
        timestampPeriod_ = properties.limits.timestampPeriod;
    }

    Device::~Device()
    {
        vkDestroyCommandPool(device_, transientPool_, nullptr);
        vkDestroyDevice(device_, nullptr);
    }

    void Device::beginLabel(VkCommandBuffer commandBuffer, const char* name) const
    {
        if (beginLabel_ != nullptr) {
            VkDebugUtilsLabelEXT label{};
            label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
            label.pLabelName = name;
            beginLabel_(commandBuffer, &label);
        }
    }

    void Device::endLabel(VkCommandBuffer commandBuffer) const
    {
        if (endLabel_ != nullptr) {
            endLabel_(commandBuffer);
        }
    }

    uint32_t Device::sampleCounts() const
    {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physical_, &properties);
        // The values of the Vulkan flags are the counts themselves. 16 and more is not worth the memory here.
        const VkSampleCountFlags both = properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts;
        return (both & (VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT | VK_SAMPLE_COUNT_8_BIT)) | 1u;
    }

    bool Device::canGenerateMipmaps(VkFormat format) const
    {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(physical_, format, &properties);
        constexpr VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                                VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
        return (properties.optimalTilingFeatures & needed) == needed;
    }

    bool Device::canSample(VkFormat format) const
    {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(physical_, format, &properties);
        constexpr VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        return (properties.optimalTilingFeatures & needed) == needed;
    }

    void Device::waitIdle() const
    {
        LENS_VK_CHECK(vkDeviceWaitIdle(device_));
    }

    bool Device::isSuitable(VkPhysicalDevice candidate) const
    {
        if (!findQueueFamilies(candidate, surface_) || !utils::supportsDeviceExtensions(candidate, surface_ != VK_NULL_HANDLE)) {
            return false;
        }

        // We draw with dynamic rendering (no render pass objects) and use the newer barrier API.
        VkPhysicalDeviceVulkan13Features features13{};
        features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features2.pNext = &features13;
        vkGetPhysicalDeviceFeatures2(candidate, &features2);
        if (features13.dynamicRendering != VK_TRUE || features13.synchronization2 != VK_TRUE) {
            return false;
        }

        // The depth buffer format must be usable as a depth attachment.
        VkFormatProperties depthProperties;
        vkGetPhysicalDeviceFormatProperties(candidate, VK_FORMAT_D32_SFLOAT, &depthProperties);
        if ((depthProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
            return false;
        }

        return surface_ == VK_NULL_HANDLE || SwapchainSupportDetails::query(candidate, surface_).adequate();
    }

    void Device::pickPhysicalDevice()
    {
        uint32_t count = 0;
        LENS_VK_CHECK(vkEnumeratePhysicalDevices(instance_, &count, nullptr));
        if (count == 0) {
            throw std::runtime_error("No Vulkan compatible GPU found!");
        }
        std::vector<VkPhysicalDevice> devices(count);
        LENS_VK_CHECK(vkEnumeratePhysicalDevices(instance_, &count, devices.data()));

        // Take the first suitable GPU, but prefer a discrete one (e.g. laptops with two GPUs).
        for (const auto& candidate : devices) {
            if (!isSuitable(candidate)) {
                continue;
            }
            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(candidate, &properties);

            if (physical_ == VK_NULL_HANDLE) {
                physical_ = candidate;
            }
            if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                physical_ = candidate;
                break;
            }
        }

        if (physical_ == VK_NULL_HANDLE) {
            throw std::runtime_error("Unable to find suitable GPU!");
        }

        families_ = *findQueueFamilies(physical_, surface_);
    }

    void Device::createLogicalDevice()
    {
        const std::set<uint32_t> uniqueFamilies{families_.graphics, families_.present};
        const float priority = 1.0f;

        std::vector<VkDeviceQueueCreateInfo> queueInfos;
        for (uint32_t family : uniqueFamilies) {
            VkDeviceQueueCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            info.queueFamilyIndex = family;
            info.queueCount = 1;
            info.pQueuePriorities = &priority;
            queueInfos.push_back(info);
        }

        // A GPU that only implements part of Vulkan (like MoltenVK) advertises "VK_KHR_portability_subset".
        // The spec requires us to enable it whenever the device offers it.
        std::vector<const char*> extensions;
        if (surface_ != VK_NULL_HANDLE) {
            extensions.assign(utils::deviceExtensions.begin(), utils::deviceExtensions.end());
        }
        uint32_t extensionCount = 0;
        vkEnumerateDeviceExtensionProperties(physical_, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> available(extensionCount);
        vkEnumerateDeviceExtensionProperties(physical_, nullptr, &extensionCount, available.data());
        for (const auto& extension : available) {
            if (std::strcmp(extension.extensionName, "VK_KHR_portability_subset") == 0) {
                extensions.push_back("VK_KHR_portability_subset");
                break;
            }
        }

        VkPhysicalDeviceVulkan13Features features13{};
        features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        features13.dynamicRendering = VK_TRUE;
        features13.synchronization2 = VK_TRUE;

        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features2.pNext = &features13;

        // Anisotropic filtering is optional: switch it on when the GPU has it.
        VkPhysicalDeviceFeatures supportedFeatures{};
        vkGetPhysicalDeviceFeatures(physical_, &supportedFeatures);
        if (supportedFeatures.samplerAnisotropy == VK_TRUE) {
            features2.features.samplerAnisotropy = VK_TRUE;
            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(physical_, &properties);
            maxSamplerAnisotropy_ = properties.limits.maxSamplerAnisotropy;
        }

        // Block-compressed textures are optional too: switch on what the GPU has (Apple GPUs have ASTC; desktop GPUs have BC).
        if (supportedFeatures.textureCompressionASTC_LDR == VK_TRUE) features2.features.textureCompressionASTC_LDR = VK_TRUE;
        if (supportedFeatures.textureCompressionBC == VK_TRUE) features2.features.textureCompressionBC = VK_TRUE;

        VkDeviceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        createInfo.pNext = &features2; // features are chained here, so pEnabledFeatures stays null
        createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
        createInfo.pQueueCreateInfos = queueInfos.data();
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
        // Device layers are deprecated: layers are enabled on the instance only.

        LENS_VK_CHECK(vkCreateDevice(physical_, &createInfo, nullptr, &device_));
        vkGetDeviceQueue(device_, families_.graphics, 0, &graphicsQueue_);
        vkGetDeviceQueue(device_, families_.present, 0, &presentQueue_);

        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = families_.graphics;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; // short-lived command buffers
        LENS_VK_CHECK(vkCreateCommandPool(device_, &poolInfo, nullptr, &transientPool_));
    }

    void Device::immediateSubmit(const std::function<void(VkCommandBuffer)>& record) const
    {
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool = transientPool_;
        allocInfo.commandBufferCount = 1;
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        LENS_VK_CHECK(vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer));

        VkFence fence = VK_NULL_HANDLE;
        // Frees the temporary objects even if recording throws.
        struct Cleanup {
            const Device& device;
            VkCommandBuffer& commandBuffer;
            VkFence& fence;
            ~Cleanup()
            {
                vkDestroyFence(device.device_, fence, nullptr);
                vkFreeCommandBuffers(device.device_, device.transientPool_, 1, &commandBuffer);
            }
        } cleanup{*this, commandBuffer, fence};

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        LENS_VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));
        record(commandBuffer);
        LENS_VK_CHECK(vkEndCommandBuffer(commandBuffer));

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        LENS_VK_CHECK(vkCreateFence(device_, &fenceInfo, nullptr, &fence));

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        LENS_VK_CHECK(vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence));
        LENS_VK_CHECK(vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX));
    }

} // Lens::Rhi::Vulkan
