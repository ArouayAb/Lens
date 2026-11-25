//
// Created by Arouay on 31/03/2023.
//

#include "Device.hpp"

namespace Lens {
    Device::Device(VkInstance* instance, VkSurfaceKHR* surface) :
        instance(instance),
        surface(surface)
    {
        pickPhysicalDevice();
        createLogicalDevice();
    }

    Device::~Device() {
        vkDestroyDevice(device, nullptr);
    }

    bool Device::isDeviceSuitable(VkPhysicalDevice candidate)
    {
        QueueFamilyIndices indices(&candidate, surface);
        bool deviceExtensionsSupported = utils::checkDeviceExensionsSupport(candidate);

        bool swapChainAdequate = false;
        if (deviceExtensionsSupported)
        {
            SwapchainSupportDetails	swapChainSupport;
            swapChainSupport.querySwapChainSupportDetails(candidate, *surface);
            swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
        }

        return indices.isComplete() && deviceExtensionsSupported && swapChainAdequate;
    }

    void Device::pickPhysicalDevice()
    {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(*instance, &deviceCount, nullptr);

        if (deviceCount == 0)
        {
            throw std::runtime_error("No vulkan compatible GPU found!");
        }

        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(*instance, &deviceCount, devices.data());

        // Take the first suitable GPU, but prefer a discrete one (e.g. laptops with two GPUs).
        for (const auto& candidate : devices)
        {
            if (!isDeviceSuitable(candidate)) continue;

            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(candidate, &properties);

            if (physicalDevice == VK_NULL_HANDLE) physicalDevice = candidate;
            if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            {
                physicalDevice = candidate;
                break;
            }
        }

        if (physicalDevice == VK_NULL_HANDLE)
        {
            throw std::runtime_error("Unable to find suitable GPU!");
        }
    }

    void Device::createLogicalDevice()
    {
        QueueFamilyIndices indices(&physicalDevice, surface);

        std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
        std::set<uint32_t> uniqueQueueFamilies = { indices.getGraphicsFamilyValue(), indices.getPresentationFamilyValue() };

        float queuePriority = 1.0f;
        for (uint32_t familyQueue : uniqueQueueFamilies)
        {
            VkDeviceQueueCreateInfo queueCreateInfo{};
            queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queueCreateInfo.queueFamilyIndex = familyQueue;
            queueCreateInfo.queueCount = 1;
            queueCreateInfo.pQueuePriorities = &queuePriority;
            queueCreateInfos.push_back(queueCreateInfo);
        }

        VkPhysicalDeviceFeatures deviceFeatures{};

        VkDeviceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
        createInfo.pQueueCreateInfos = queueCreateInfos.data();
        createInfo.pEnabledFeatures = &deviceFeatures;

        // A device that only implements part of Vulkan (like MoltenVK) advertises "VK_KHR_portability_subset".
        // The spec requires us to enable it whenever the device offers it.
        std::vector<const char*> enabledDeviceExtensions = utils::deviceExtensions;
        uint32_t deviceExtensionCount = 0;
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &deviceExtensionCount, nullptr);
        std::vector<VkExtensionProperties> availableDeviceExtensions(deviceExtensionCount);
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &deviceExtensionCount, availableDeviceExtensions.data());
        for (const auto& extension : availableDeviceExtensions)
        {
            if (std::strcmp(extension.extensionName, "VK_KHR_portability_subset") == 0)
            {
                enabledDeviceExtensions.push_back("VK_KHR_portability_subset");
                break;
            }
        }

        createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledDeviceExtensions.size());
        createInfo.ppEnabledExtensionNames = enabledDeviceExtensions.data();

        // Device layers are deprecated: layers are enabled on the instance only.
        createInfo.enabledLayerCount = 0;

        if (vkCreateDevice(physicalDevice, &createInfo, nullptr, &device) != VK_SUCCESS)
        {
            throw std::runtime_error("Failed to create logical device!");
        }

        vkGetDeviceQueue(device, indices.getGraphicsFamilyValue(), 0, &graphicsQueue);
        vkGetDeviceQueue(device, indices.getPresentationFamilyValue(), 0, &presentationQueue);
    }

    VkPhysicalDevice *Device::getPhysicalDevice() {
        return &physicalDevice;
    }

    VkDevice *Device::getDevice() {
        return &device;
    }

    VkQueue *Device::getGraphicsQueue() {
        return &graphicsQueue;
    }

    VkQueue *Device::getPresentationQueue() {
        return &presentationQueue;
    }
} // Lens