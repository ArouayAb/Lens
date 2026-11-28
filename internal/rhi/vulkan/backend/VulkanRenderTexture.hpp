#pragma once

#include <vulkan/vulkan_core.h>
#include "rhi/Resources.hpp"
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/memory/Image.hpp"
#include <memory>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // The Vulkan side of a render texture: the image that is read (always one sample per pixel), a multisampled image to draw into when the
    // texture is anti-aliased (its samples are averaged into the first one when the pass ends), an optional depth image, and the sampler.
    // The command list moves the read image between the layouts of drawing and reading; see VulkanCommandList::beginRendering. Must be
    // destroyed before the device it was created from, and not while the GPU still uses it.
    class VulkanRenderTexture final : public Rhi::RenderTexture {
    public:
        VulkanRenderTexture(const Allocator& allocator, const Device& device, const RenderTextureDesc& desc);
        ~VulkanRenderTexture() override;

        [[nodiscard]] Rhi::Extent extent() const noexcept override { return desc_.extent; }
        [[nodiscard]] uint32_t mipLevels() const noexcept override { return desc_.mipLevels; }
        [[nodiscard]] Rhi::Format colorFormat() const noexcept override { return desc_.colorFormat; }
        [[nodiscard]] Rhi::Format depthFormat() const noexcept override { return desc_.depthFormat; }
        [[nodiscard]] uint32_t samples() const noexcept override { return desc_.samples; }
        [[nodiscard]] bool isCube() const noexcept override { return desc_.cube; }
        [[nodiscard]] uint32_t extraColorCount() const noexcept override { return static_cast<uint32_t>(extra_.size()); }
        [[nodiscard]] Rhi::Format extraColorFormat(uint32_t index) const { return desc_.extraColorFormats.at(index); }
        // One of the extra colour images (0 is the first after the colour image).
        [[nodiscard]] const Image& extraColor(uint32_t index) const { return *extra_.at(index); }

        // The image shaders read: the colour image, or the depth image of a depth texture.
        [[nodiscard]] const Image& readImage() const noexcept { return color_ ? *color_ : *depth_; }
        // The colour image; null in a depth texture.
        [[nodiscard]] const Image* color() const noexcept { return color_.get(); }
        // The image that is drawn into when the texture is anti-aliased; null otherwise.
        [[nodiscard]] const Image* multisampled() const noexcept { return multisampled_.get(); }
        [[nodiscard]] const Image* depth() const noexcept { return depth_.get(); }
        [[nodiscard]] VkSampler sampler() const noexcept { return sampler_; }
        // A view of one face and mip level of a cube texture, to draw into it.
        [[nodiscard]] VkImageView faceView(uint32_t face, uint32_t mip) const { return faceViews_.at(static_cast<size_t>(face) * desc_.mipLevels + mip); }

    private:
        VkDevice device_;
        RenderTextureDesc desc_;
        std::unique_ptr<Image> color_;
        std::unique_ptr<Image> multisampled_;
        std::vector<std::unique_ptr<Image>> extra_; // the images of RenderTextureDesc::extraColorFormats
        std::unique_ptr<Image> depth_;
        VkSampler sampler_{VK_NULL_HANDLE};
        std::vector<VkImageView> faceViews_; // cube textures: [face * mipLevels + mip]
    };

} // Lens::Rhi::Vulkan
