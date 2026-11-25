#pragma once

#include "rhi/RenderTarget.hpp"
#include "util/Log.hpp"
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/CommandBuffers.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/GpuTimer.hpp"
#include "rhi/vulkan/Image.hpp"
#include "rhi/vulkan/Synchronization.hpp"
#include "rhi/vulkan/VulkanCommandList.hpp"
#include <memory>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // Draws into an image that is never shown: headless rendering, screenshots, tests. It needs no window,
    // no surface and no swapchain. Must be destroyed before the device it was created from.
    class VulkanOffscreenTarget final : public Rhi::OffscreenTarget {
    public:
        VulkanOffscreenTarget(const Device& device, const Allocator& allocator, Rhi::Extent extent, uint32_t samples = 1);
        ~VulkanOffscreenTarget() override;

        [[nodiscard]] Rhi::Extent extent() const override { return extent_; }
        // sRGB, so the stored bytes are what a window would show (and what a PNG expects).
        [[nodiscard]] Rhi::Format colorFormat() const override { return Rhi::Format::Rgba8Srgb; }
        [[nodiscard]] Rhi::Format depthFormat() const override { return Rhi::Format::Depth32Float; }
        [[nodiscard]] uint32_t framesInFlight() const override { return framesInFlight_; }
        [[nodiscard]] uint32_t frameIndex() const override { return currentFrame_; }
        [[nodiscard]] const std::vector<Rhi::GpuTiming>& gpuTimings() const override { return gpuTimer_.results(); }
        // Fixed when the target is made: the colour and depth images were created for it.
        [[nodiscard]] uint32_t samples() const override { return samples_; }

        [[nodiscard]] Rhi::CommandList* beginFrame() override;
        void endFrame() override;
        [[nodiscard]] ImageData readback() override;

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        const Device& device_;
        const Allocator& allocator_;
        Rhi::Extent extent_;
        uint32_t samples_;

        CommandBuffers commandBuffers_;
        GpuTimer gpuTimer_;
        VulkanCommandList commandList_;
        std::unique_ptr<Image> color_; // the picture that is read back (one sample, the resolved one when anti-aliasing)
        std::vector<std::unique_ptr<Image>> multisampledColor_; // with anti-aliasing: what is drawn into, one per frame in flight
        std::vector<std::unique_ptr<Image>> depthImages_; // one per frame in flight
        std::unique_ptr<Synchronization> sync_;           // only its fences are used

        uint32_t currentFrame_{0};
        bool frameOpen_{false};
        bool hasFinishedFrame_{false};
    };

} // Lens::Rhi::Vulkan
