#include "rhi/vulkan/Device.hpp"
#include "util/Log.hpp"

#include <cstring>
#include <set>
#include <stdexcept>
#include <vector>
#include "rhi/vulkan/Extensions.hpp"
#include "rhi/vulkan/SwapchainSupportDetails.hpp"

namespace Lens::Rhi::Vulkan {

    Device::Device(const Instance& instance, VkSurfaceKHR surface) :
        instance_(instance.handle()),
        surface_(surface)
    {
        LENS_LOG_BEGIN(info, "Device::Device", instance, surface);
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
        LENS_LOG_END(info, "Device::Device");
    }

    Device::~Device()
    {
        LENS_LOG_BEGIN(info, "Device::~Device");
        vkDestroyCommandPool(device_, transientPool_, nullptr);
        vkDestroyDevice(device_, nullptr);
        LENS_LOG_END(info, "Device::~Device");
    }

    void Device::beginLabel(VkCommandBuffer commandBuffer, const char* name) const
    {
        LENS_LOG_BEGIN(debug, "Device::beginLabel", commandBuffer, name);
        if (beginLabel_ != nullptr) {
            VkDebugUtilsLabelEXT label{};
            label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
            label.pLabelName = name;
            beginLabel_(commandBuffer, &label);
        }
        LENS_LOG_END(debug, "Device::beginLabel");
    }

    void Device::endLabel(VkCommandBuffer commandBuffer) const
    {
        LENS_LOG_BEGIN(debug, "Device::endLabel", commandBuffer);
        if (endLabel_ != nullptr) {
            endLabel_(commandBuffer);
        }
        LENS_LOG_END(debug, "Device::endLabel");
    }

    uint32_t Device::sampleCounts() const
    {
        LENS_LOG_BEGIN(debug, "Device::sampleCounts");
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physical_, &properties);
        // The values of the Vulkan flags are the counts themselves. 16 and more is not worth the memory here.
        const VkSampleCountFlags both = properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts;
        LENS_RETURN(debug, "Device::sampleCounts", (both & (VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT | VK_SAMPLE_COUNT_8_BIT)) | 1u);
    }

    bool Device::canGenerateMipmaps(VkFormat format) const
    {
        LENS_LOG_BEGIN(debug, "Device::canGenerateMipmaps", format);
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(physical_, format, &properties);
        constexpr VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                                VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
        LENS_RETURN(debug, "Device::canGenerateMipmaps", (properties.optimalTilingFeatures & needed) == needed);
    }

    void Device::waitIdle() const
    {
        LENS_LOG_BEGIN(debug, "Device::waitIdle");
        LENS_VK_CHECK(vkDeviceWaitIdle(device_));
        LENS_LOG_END(debug, "Device::waitIdle");
    }

    bool Device::isSuitable(VkPhysicalDevice candidate) const
    {
        LENS_LOG_BEGIN(debug, "Device::isSuitable", candidate);
        if (!findQueueFamilies(candidate, surface_) || !utils::supportsDeviceExtensions(candidate, surface_ != VK_NULL_HANDLE)) {
            { LENS_LOG_END(debug, "Device::isSuitable", false); return false; }
        }

        // We draw with dynamic rendering (no render pass objects) and use the newer barrier API.
        VkPhysicalDeviceVulkan13Features features13{};
        features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features2.pNext = &features13;
        vkGetPhysicalDeviceFeatures2(candidate, &features2);
        if (features13.dynamicRendering != VK_TRUE || features13.synchronization2 != VK_TRUE) {
            { LENS_LOG_END(debug, "Device::isSuitable", false); return false; }
        }

        // The depth buffer format must be usable as a depth attachment.
        VkFormatProperties depthProperties;
        vkGetPhysicalDeviceFormatProperties(candidate, VK_FORMAT_D32_SFLOAT, &depthProperties);
        if ((depthProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
            { LENS_LOG_END(debug, "Device::isSuitable", false); return false; }
        }

        LENS_RETURN(debug, "Device::isSuitable", surface_ == VK_NULL_HANDLE || SwapchainSupportDetails::query(candidate, surface_).adequate());
    }

    void Device::pickPhysicalDevice()
    {
        LENS_LOG_BEGIN(debug, "Device::pickPhysicalDevice");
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
        LENS_LOG_END(debug, "Device::pickPhysicalDevice");
    }

    void Device::createLogicalDevice()
    {
        LENS_LOG_BEGIN(debug, "Device::createLogicalDevice");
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
        LENS_LOG_END(debug, "Device::createLogicalDevice");
    }

    void Device::immediateSubmit(const std::function<void(VkCommandBuffer)>& record) const
    {
        LENS_LOG_BEGIN(debug, "Device::immediateSubmit", record);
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
                LENS_LOG_BEGIN(debug, "Device::immediateSubmit::Cleanup::~Cleanup");
                vkDestroyFence(device.device_, fence, nullptr);
                vkFreeCommandBuffers(device.device_, device.transientPool_, 1, &commandBuffer);
                LENS_LOG_END(debug, "Device::immediateSubmit::Cleanup::~Cleanup");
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
        LENS_LOG_END(debug, "Device::immediateSubmit");
    }

} // Lens::Rhi::Vulkan
