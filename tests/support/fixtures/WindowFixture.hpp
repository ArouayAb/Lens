#pragma once

// A hidden window with a Vulkan surface and a GPU that can present to it, for tests of the swapchain classes.
// Tests that use it skip themselves where there is no display or no GPU that can present.

#include <memory>
#include <stdexcept>
#include "platform/window/GlfwWindow.hpp"
#include "platform/input/InputImpl.hpp"
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/core/Instance.hpp"
#include "rhi/vulkan/swapchain/Surface.hpp"
#include "fixtures/HiddenWindow.hpp"

namespace LensTest {

    struct WindowGpu {
        Lens::Internal::InputImpl input;
        std::unique_ptr<Lens::Internal::GlfwWindow> window;
        std::unique_ptr<Lens::Rhi::Vulkan::Instance> instance;
        std::unique_ptr<Lens::Rhi::Vulkan::Surface> surface;
        std::unique_ptr<Lens::Rhi::Vulkan::Device> device;
        std::unique_ptr<Lens::Rhi::Vulkan::Allocator> allocator;

        // Throws where something is missing; makeWindowGpu() turns that into "nothing".
        WindowGpu(int width, int height)
        {
            window = makeHiddenWindow(input, width, height);
            if (!window) throw std::runtime_error("no window");
            instance = std::make_unique<Lens::Rhi::Vulkan::Instance>(true);
            surface = std::make_unique<Lens::Rhi::Vulkan::Surface>(window->handle(), *instance);
            device = std::make_unique<Lens::Rhi::Vulkan::Device>(*instance, surface->handle());
            allocator = std::make_unique<Lens::Rhi::Vulkan::Allocator>(*instance, *device);
        }

        // The pieces go in the reverse of the order they were made, which the members' own order would not give for unique_ptrs of this kind.
        ~WindowGpu()
        {
            allocator.reset();
            device.reset();
            surface.reset();
            instance.reset();
            window.reset();
        }
    };

    inline std::unique_ptr<WindowGpu> makeWindowGpu(int width = 320, int height = 200)
    {
        try {
            return std::make_unique<WindowGpu>(width, height);
        } catch (const std::exception&) {
            return nullptr;
        }
    }

} // namespace LensTest

#define REQUIRE_WINDOW_GPU(name)                                                \
    auto name = ::LensTest::makeWindowGpu();                                    \
    if (!(name)) {                                                              \
        MESSAGE("No display and GPU to present to, test skipped");              \
        return;                                                                 \
    }
