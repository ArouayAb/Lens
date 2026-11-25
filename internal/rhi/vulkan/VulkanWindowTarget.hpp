#pragma once

#include "rhi/Device.hpp"
#include "util/Log.hpp"
#include "rhi/RenderTarget.hpp"
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/CommandBuffers.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/GpuTimer.hpp"
#include "rhi/vulkan/Image.hpp"
#include "rhi/vulkan/Surface.hpp"
#include "rhi/vulkan/Swapchain.hpp"
#include "rhi/vulkan/SwapchainImageViews.hpp"
#include "rhi/vulkan/Synchronization.hpp"
#include "rhi/vulkan/VulkanCommandList.hpp"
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

        [[nodiscard]] const std::vector<Rhi::GpuTiming>& gpuTimings() const override { return gpuTimer_.results(); }

        [[nodiscard]] uint32_t samples() const override { return samples_; }
        // Takes effect at the start of the next frame, when the depth and multisampled colour images are made again. A count the GPU
        // does not support is an error.
        void setSamples(uint32_t samples) override;

        [[nodiscard]] uint32_t supportedVsyncModes() const override { return supportedVsync_; }
        [[nodiscard]] Rhi::VsyncMode vsync() const override { return vsync_; }
        // Takes effect at the start of the next frame, when the swapchain is rebuilt with the new present mode.
        void setVsync(Rhi::VsyncMode mode) override;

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
        GpuTimer gpuTimer_;
        Rhi::Extent lastWindowSize_{}; // window size when the swapchain was last (re)built
        VulkanCommandList commandList_;
        std::unique_ptr<Swapchain> swapchain_;
        std::unique_ptr<SwapchainImageViews> imageViews_;
        std::vector<std::unique_ptr<Image>> depthImages_; // one per frame in flight
        std::vector<std::unique_ptr<Image>> multisampledColor_; // with anti-aliasing: what is drawn into, one per frame in flight
        std::unique_ptr<Synchronization> sync_;

        Rhi::VsyncMode vsync_{Rhi::VsyncMode::On};
        uint32_t supportedVsync_{0};
        bool vsyncChanged_{false};
        uint32_t samples_{1};
        bool samplesChanged_{false};

        uint32_t currentFrame_{0};
        uint32_t imageIndex_{0};
        bool frameOpen_{false};
    };

} // Lens::Rhi::Vulkan
