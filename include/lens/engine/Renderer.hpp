#pragma once

#include <lens/platform/Window.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/CommandBuffers.hpp>
#include <lens/rhi/vulkan/Debug.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Framebuffers.hpp>
#include <lens/rhi/vulkan/GraphicsPipeline.hpp>
#include <lens/rhi/vulkan/Instance.hpp>
#include <lens/rhi/vulkan/RenderPass.hpp>
#include <lens/rhi/vulkan/Surface.hpp>
#include <lens/rhi/vulkan/Swapchain.hpp>
#include <lens/rhi/vulkan/SwapchainImageViews.hpp>
#include <lens/rhi/vulkan/Synchronization.hpp>
#include <lens/rhi/vulkan/VertexBuffer.hpp>
#include <lens/common/Immovable.hpp>
#include <memory>

namespace Lens::Engine {

    namespace Vk = Rhi::Vulkan;

    // Owns every Vulkan object and runs the frame loop.
    // Members are declared in dependency order: they are created top to bottom and destroyed bottom to top.
    class Renderer : Immovable {
    public:
        Renderer();
        ~Renderer();

        void drawFrame();
        void start();

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        void recreateSwapchain();
        void createSwapchainResources();

        // These live for the whole run.
        Platform::Window window_;
        Vk::Instance instance_;
        Vk::Surface surface_{window_, instance_};
        Vk::Debug debug_{instance_};
        Vk::Device device_{instance_, surface_};
        Vk::Allocator allocator_{instance_, device_};
        std::unique_ptr<Vk::VertexBuffer> vertexBuffer_;
        std::unique_ptr<Vk::CommandBuffers> commandBuffers_;

        // These depend on the window size and are rebuilt on resize.
        std::unique_ptr<Vk::Swapchain> swapchain_;
        std::unique_ptr<Vk::SwapchainImageViews> imageViews_;
        std::unique_ptr<Vk::RenderPass> renderPass_;
        std::unique_ptr<Vk::GraphicsPipeline> pipeline_;
        std::unique_ptr<Vk::Framebuffers> framebuffers_;
        std::unique_ptr<Vk::Synchronization> sync_;

        uint32_t currentFrame_{0};
    };

} // Lens::Engine
