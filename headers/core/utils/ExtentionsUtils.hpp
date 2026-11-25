//
// Created by Arouay on 30/03/2023.
//

#pragma once


#include <vulkan/vulkan_core.h>
#include <vector>
#include <string>
#include <stdexcept>
#include <set>
#include <algorithm>
#include <cstring>
#include <GLFW/glfw3.h>

namespace Lens::utils {
    extern std::vector<const char*> deviceExtensions;
    std::vector<const char*> getRequiredExtensions();
    void checkExtensionsCompatibility(
            std::vector<const char*>& glfwExtensions,
            std::vector<VkExtensionProperties>& vkCompatibleExtensions
    );

    bool checkDeviceExensionsSupport(VkPhysicalDevice device);
}
