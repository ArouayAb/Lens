//
// Created by Arouay on 30/03/2023.
//

#include "ExtentionsUtils.hpp"
#include "Constants.hpp"

namespace Lens::utils {
    std::vector<const char*> deviceExtensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    std::vector<const char*> getRequiredExtensions()
    {
        uint32_t glfwExtensionCount = 0;
        const char** glfwExtensions;

        glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
        std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount); // (first, last)

        if (constants::enable_Validation_Layers)
        {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

#ifdef __APPLE__
        // MoltenVK is a "portability" driver: the loader hides it unless this extension is enabled.
        // GLFW may already add it, and listing an extension twice is invalid, so check first.
        bool hasPortabilityEnumeration = std::any_of(extensions.begin(), extensions.end(), [](const char* name) {
            return std::strcmp(name, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME) == 0;
        });
        if (!hasPortabilityEnumeration)
        {
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        }
#endif
        return extensions;
    }

    void checkExtensionsCompatibility(std::vector<const char*>& glfwExtensions, std::vector<VkExtensionProperties>& vkCompatibleExtensions)
    {
        std::vector<std::string> vkCompatibleExtensionName;
        for (auto& ie : vkCompatibleExtensions)
        {
            std::string bufferName(ie.extensionName);
            vkCompatibleExtensionName.push_back(bufferName);
        }

        for (auto& ie : glfwExtensions)
        {
            if (vkCompatibleExtensionName.end() == std::find(vkCompatibleExtensionName.begin(), vkCompatibleExtensionName.end(), ie))
            {
                std::string extensionName(ie);
                throw std::runtime_error("\nMissing Vulkan extension: " + extensionName);
            }
        }
    }

    bool checkDeviceExensionsSupport(VkPhysicalDevice device)
    {
        uint32_t availableDeviceExtensionsCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &availableDeviceExtensionsCount, nullptr);

        std::vector<VkExtensionProperties> availableDeviceExtensions(availableDeviceExtensionsCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &availableDeviceExtensionsCount, availableDeviceExtensions.data());

        std::set<std::string> requiredExtensions( deviceExtensions.begin(), deviceExtensions.end() );
        for (const auto& extension : availableDeviceExtensions)
        {
            requiredExtensions.erase(extension.extensionName);
        }

        return requiredExtensions.empty();
    }
}