#pragma once

#include <memory>
#include "Allocator.hpp"
#include "CommandBuffers.hpp"
#include "Debug.hpp"
#include "Device.hpp"
#include "Framebuffers.hpp"
#include "GraphicsPipeline.hpp"
#include "Instance.hpp"
#include "RenderPass.hpp"
#include "Surface.hpp"
#include "Swapchain.hpp"
#include "SwapchainImageViews.hpp"
#include "Synchronization.hpp"
#include "VertexBuffer.hpp"
#include "VkUtils.hpp"
#include "Window.hpp"

namespace Lens::Core {

    // Owns every Vulkan object and runs the frame loop.
    // Members are declared in dependency order: they are created top to bottom and destroyed bottom to top.
    class Core : Immovable {
    public:
        Core();
        ~Core();

        void drawFrame();
        void start();

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        void recreateSwapchain();
        void createSwapchainResources();

        // These live for the whole run.
        Window window_;
        Instance instance_;
        Surface surface_{window_, instance_};
        Debug debug_{instance_};
        Device device_{instance_, surface_};
        Allocator allocator_{instance_, device_};
        std::unique_ptr<VertexBuffer> vertexBuffer_;
        std::unique_ptr<CommandBuffers> commandBuffers_;

        // These depend on the window size and are rebuilt on resize.
        std::unique_ptr<Swapchain> swapchain_;
        std::unique_ptr<SwapchainImageViews> imageViews_;
        std::unique_ptr<RenderPass> renderPass_;
        std::unique_ptr<GraphicsPipeline> pipeline_;
        std::unique_ptr<Framebuffers> framebuffers_;
        std::unique_ptr<Synchronization> sync_;

        uint32_t currentFrame_{0};
    };

} // Lens::Core
