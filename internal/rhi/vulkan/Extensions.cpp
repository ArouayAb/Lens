#include "rhi/vulkan/Extensions.hpp"
#include "util/Log.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>
#include "rhi/vulkan/Constants.hpp"

namespace Lens::Rhi::Vulkan::utils {

    std::vector<const char*> getRequiredInstanceExtensions(bool withSurface)
    {
        LENS_LOG_BEGIN(debug, "getRequiredInstanceExtensions", withSurface);
        std::vector<const char*> extensions;
        if (withSurface) {
            uint32_t glfwExtensionCount = 0;
            const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
            if (glfwExtensions == nullptr) {
                throw std::runtime_error("GLFW reports that Vulkan is not available");
            }
            extensions.assign(glfwExtensions, glfwExtensions + glfwExtensionCount);
        }

        if (constants::enable_Validation_Layers) {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

#ifdef __APPLE__
        // MoltenVK is a "portability" driver: the loader hides it unless this extension is enabled.
        // GLFW may already add it, and listing an extension twice is invalid, so check first.
        const bool hasPortabilityEnumeration = std::any_of(extensions.begin(), extensions.end(), [](const char* name) {
            return std::strcmp(name, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME) == 0;
        });
        if (!hasPortabilityEnumeration) {
            extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        }
#endif
        { LENS_LOG_END(debug, "getRequiredInstanceExtensions", extensions); return extensions; }
    }

    bool instanceExtensionAvailable(const char* name)
    {
        LENS_LOG_BEGIN(debug, "instanceExtensionAvailable", name);
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());
        LENS_RETURN(debug, "instanceExtensionAvailable", std::any_of(available.begin(), available.end(), [name](const VkExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; }));
    }

    void checkInstanceExtensions(const std::vector<const char*>& required)
    {
        LENS_LOG_BEGIN(debug, "checkInstanceExtensions", required);
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());

        for (const char* name : required) {
            const bool found = std::any_of(available.begin(), available.end(), [name](const VkExtensionProperties& e) {
                return std::strcmp(e.extensionName, name) == 0;
            });
            if (!found) {
                throw std::runtime_error(std::string("Missing Vulkan instance extension: ") + name);
            }
        }
        LENS_LOG_END(debug, "checkInstanceExtensions");
    }

    bool supportsDeviceExtensions(VkPhysicalDevice device, bool needSwapchain)
    {
        LENS_LOG_BEGIN(debug, "supportsDeviceExtensions", device, needSwapchain);
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &count, available.data());

        std::set<std::string> missing;
        if (needSwapchain) {
            missing.insert(deviceExtensions.begin(), deviceExtensions.end());
        }
        for (const auto& extension : available) {
            missing.erase(extension.extensionName);
        }
        LENS_RETURN(debug, "supportsDeviceExtensions", missing.empty());
    }

} // Lens::Rhi::Vulkan::utils
