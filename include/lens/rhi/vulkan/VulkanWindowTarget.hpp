#pragma once

#include <lens/rhi/Device.hpp>
#include <lens/rhi/RenderTarget.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/CommandBuffers.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Image.hpp>
#include <lens/rhi/vulkan/Surface.hpp>
#include <lens/rhi/vulkan/Swapchain.hpp>
#include <lens/rhi/vulkan/SwapchainImageViews.hpp>
#include <lens/rhi/vulkan/Synchronization.hpp>
#include <lens/rhi/vulkan/VulkanCommandList.hpp>
#include <memory>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // Draws into a window. Owns the swapchain, the depth images and the frame synchronization, and
    // rebuilds them when the window changes size. Must be destroyed before the device it was created from.
    class VulkanWindowTarget final : public Rhi::RenderTarget {
    public:
        VulkanWindowTarget(const Surface& surface, const Device& device, const Allocator& allocator, Rhi::NativeWindow window);
        ~VulkanWindowTarget() override;

        [[nodiscard]] Rhi::Extent extent() const override;
        [[nodiscard]] Rhi::Format colorFormat() const override;
        [[nodiscard]] Rhi::Format depthFormat() const override { return Rhi::Format::Depth32Float; }
        [[nodiscard]] uint32_t framesInFlight() const override { return framesInFlight_; }
        [[nodiscard]] uint32_t frameIndex() const override { return currentFrame_; }

        [[nodiscard]] Rhi::CommandList* beginFrame() override;
        void endFrame() override;

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        void recreate(Rhi::Extent windowSize);
        void createSwapchainResources();

        const Surface& surface_;
        const Device& device_;
        const Allocator& allocator_;
        Rhi::NativeWindow window_;

        CommandBuffers commandBuffers_;
        Rhi::Extent lastWindowSize_{}; // window size when the swapchain was last (re)built
        VulkanCommandList commandList_;
        std::unique_ptr<Swapchain> swapchain_;
        std::unique_ptr<SwapchainImageViews> imageViews_;
        std::vector<std::unique_ptr<Image>> depthImages_; // one per frame in flight
        std::unique_ptr<Synchronization> sync_;

        uint32_t currentFrame_{0};
        uint32_t imageIndex_{0};
        bool frameOpen_{false};
    };

} // Lens::Rhi::Vulkan
