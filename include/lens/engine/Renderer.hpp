#pragma once

#include <lens/common/Immovable.hpp>
#include <lens/engine/Camera.hpp>
#include <lens/platform/Window.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/Buffer.hpp>
#include <lens/rhi/vulkan/CommandBuffers.hpp>
#include <lens/rhi/vulkan/Debug.hpp>
#include <lens/rhi/vulkan/Descriptors.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Image.hpp>
#include <lens/rhi/vulkan/Instance.hpp>
#include <lens/rhi/vulkan/Mesh.hpp>
#include <lens/rhi/vulkan/MeshPipeline.hpp>
#include <lens/rhi/vulkan/Surface.hpp>
#include <lens/rhi/vulkan/Swapchain.hpp>
#include <lens/rhi/vulkan/SwapchainImageViews.hpp>
#include <lens/rhi/vulkan/Synchronization.hpp>
#include <lens/rhi/vulkan/Texture.hpp>
#include <array>
#include <memory>
#include <vector>

namespace Lens::Engine {

    namespace Vk = Rhi::Vulkan;

    // Owns every Vulkan object and runs the frame loop. A prototype: it draws a fixed scene.
    // Members are declared in dependency order: they are created top to bottom and destroyed bottom to top.
    class Renderer : Immovable {
    public:
        Renderer();
        ~Renderer();

        void drawFrame();
        void start();

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        // What each frame in flight owns: its uniform buffer and the descriptor set that points to it.
        struct FrameResources {
            std::unique_ptr<Vk::Buffer> uniforms;
            VkDescriptorSet descriptorSet{VK_NULL_HANDLE};
        };

        void recreateSwapchain();
        void createSwapchainResources();
        void updateUniforms();
        void recordFrame(VkCommandBuffer commandBuffer, uint32_t imageIndex);
        [[nodiscard]] double sceneTime() const;

        // These live for the whole run.
        Platform::Window window_;
        Vk::Instance instance_;
        Vk::Surface surface_{window_, instance_};
        Vk::Debug debug_{instance_};
        Vk::Device device_{instance_, surface_};
        Vk::Allocator allocator_{instance_, device_};
        std::unique_ptr<Vk::Mesh> cube_;
        std::unique_ptr<Vk::Texture> texture_;
        std::unique_ptr<Vk::DescriptorSetLayout> frameLayout_;
        std::unique_ptr<Vk::DescriptorSetLayout> materialLayout_;
        std::unique_ptr<Vk::DescriptorPool> descriptorPool_;
        std::array<FrameResources, framesInFlight_> frames_;
        VkDescriptorSet materialSet_{VK_NULL_HANDLE};
        std::unique_ptr<Vk::CommandBuffers> commandBuffers_;

        // These depend on the window size and are rebuilt on resize.
        std::unique_ptr<Vk::Swapchain> swapchain_;
        std::unique_ptr<Vk::SwapchainImageViews> imageViews_;
        std::vector<std::unique_ptr<Vk::Image>> depthImages_; // one per frame in flight
        std::unique_ptr<Vk::MeshPipeline> pipeline_;
        std::unique_ptr<Vk::Synchronization> sync_;

        Camera camera_;
        uint32_t currentFrame_{0};
    };

} // Lens::Engine
