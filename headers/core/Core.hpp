//
// Created by Arouay on 03/04/2023.
//

#pragma once

#include "Window.hpp"
#include "Instance.hpp"
#include "Surface.hpp"
#include "Device.hpp"
#include "Swapchain.hpp"
#include "SwapchainImageViews.hpp"
#include "RenderPass.hpp"
#include "GraphicsPipeline.hpp"
#include "Framebuffers.hpp"
#include "CommandBuffers.hpp"
#include "Synchronization.hpp"
#include "VertexBuffer.hpp"

namespace Lens::Core {

    class Core {
    private:
        uint32_t currentFrame = 0;
        static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;
        std::unique_ptr<Window> window;
        std::unique_ptr<Instance> instance;
        std::unique_ptr<Surface> surface;
        std::unique_ptr<Debug> debug;
        std::unique_ptr<Device> device;
        std::unique_ptr<Swapchain> swapchain;
        std::unique_ptr<SwapchainImageViews> swapchainImageViews;
        std::unique_ptr<RenderPass> renderPass;
        std::unique_ptr<GraphicsPipeline> graphicsPipeline;
        std::unique_ptr<Framebuffers> framebuffers;
        std::unique_ptr<VertexBuffer> vertexBuffer;
        std::unique_ptr<CommandBuffers> commandBuffers;
        std::unique_ptr<Synchronization> synchronization;

        void recreateSwapchain();
    public:
        Core();

        void drawFrame();
        void start();
    };

} // Lens
