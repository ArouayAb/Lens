//
// Created by Arouay on 31/03/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <GLFW/glfw3.h>

namespace Lens {

    class Surface {
    private:
        GLFWwindow* window;
        VkInstance* instance;
        VkSurfaceKHR surface{};
    public:
        Surface(GLFWwindow* window, VkInstance* instance);
        ~Surface();

        VkSurfaceKHR* getSurface();
    };

} // Lens
