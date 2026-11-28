#pragma once

// A real window for tests that need one, kept invisible. Tests that use it skip themselves (the helper returns nullptr)
// where there is no display, for example on a build server.

#include <memory>
#include <GLFW/glfw3.h>
#include "platform/window/GlfwWindow.hpp"
#include "platform/input/InputImpl.hpp"

namespace LensTest {

    inline std::unique_ptr<Lens::Internal::GlfwWindow> makeHiddenWindow(Lens::Internal::InputImpl& input, int width = 320, int height = 200)
    {
        if (glfwInit() != GLFW_TRUE) {
            return nullptr;
        }
        // Hints stay set while GLFW is initialised, and the window constructor initialises it again without resetting them.
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        try {
            return std::make_unique<Lens::Internal::GlfwWindow>(Lens::Internal::WindowSettings{"test window", {width, height}, true}, input);
        } catch (const std::exception&) {
            glfwTerminate();
            return nullptr;
        }
    }

} // namespace LensTest
