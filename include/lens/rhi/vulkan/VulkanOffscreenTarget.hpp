#pragma once

#include <lens/rhi/RenderTarget.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/CommandBuffers.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Image.hpp>
#include <lens/rhi/vulkan/Synchronization.hpp>
#include <lens/rhi/vulkan/VulkanCommandList.hpp>
#include <memory>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // Draws into an image that is never shown: headless rendering, screenshots, tests. It needs no window,
    // no surface and no swapchain. Must be destroyed before the device it was created from.
    class VulkanOffscreenTarget final : public Rhi::OffscreenTarget {
    public:
        VulkanOffscreenTarget(const Device& device, const Allocator& allocator, Rhi::Extent extent);
        ~VulkanOffscreenTarget() override;

        [[nodiscard]] Rhi::Extent extent() const override { return extent_; }
        // sRGB, so the stored bytes are what a window would show (and what a PNG expects).
        [[nodiscard]] Rhi::Format colorFormat() const override { return Rhi::Format::Rgba8Srgb; }
        [[nodiscard]] Rhi::Format depthFormat() const override { return Rhi::Format::Depth32Float; }
        [[nodiscard]] uint32_t framesInFlight() const override { return framesInFlight_; }
        [[nodiscard]] uint32_t frameIndex() const override { return currentFrame_; }

        [[nodiscard]] Rhi::CommandList* beginFrame() override;
        void endFrame() override;
        [[nodiscard]] ImageData readback() override;

    private:
        static constexpr uint32_t framesInFlight_ = 2;

        const Device& device_;
        const Allocator& allocator_;
        Rhi::Extent extent_;

        CommandBuffers commandBuffers_;
        VulkanCommandList commandList_;
        std::unique_ptr<Image> color_;
        std::vector<std::unique_ptr<Image>> depthImages_; // one per frame in flight
        std::unique_ptr<Synchronization> sync_;           // only its fences are used

        uint32_t currentFrame_{0};
        bool frameOpen_{false};
        bool hasFinishedFrame_{false};
    };

} // Lens::Rhi::Vulkan
