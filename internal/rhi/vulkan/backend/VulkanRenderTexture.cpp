#include "rhi/vulkan/backend/VulkanRenderTexture.hpp"

#include <stdexcept>
#include "rhi/vulkan/core/VkUtils.hpp"
#include "rhi/vulkan/backend/VulkanResources.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkFilter filterOf(FilterMode mode)
        {
            return mode == FilterMode::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        }

        VkSamplerAddressMode addressOf(WrapMode mode)
        {
            switch (mode) {
                case WrapMode::Repeat: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
                case WrapMode::ClampToEdge: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                case WrapMode::MirroredRepeat: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            }
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }

    } // namespace

    VulkanRenderTexture::VulkanRenderTexture(const Allocator& allocator, const Device& device, const RenderTextureDesc& desc) :
        device_(device.handle()), desc_(desc)
    {
        if (desc.extent.width == 0 || desc.extent.height == 0) throw std::invalid_argument("A render texture needs a size");
        const bool depthOnly = desc.colorFormat == Format::Undefined;
        if (!depthOnly && desc.colorFormat != Format::Rgba16Float && desc.colorFormat != Format::Rgba8Unorm && desc.colorFormat != Format::Rgba8Srgb) {
            throw std::invalid_argument("A render texture's colour format must be Rgba16Float, Rgba8Unorm or Rgba8Srgb, or Undefined for a depth texture");
        }
        if (depthOnly && (desc.depthFormat == Format::Undefined || desc.samples != 1)) {
            throw std::invalid_argument("A depth texture needs a depth format and one sample");
        }
        if (desc.depthFormat != Format::Undefined && desc.depthFormat != Format::Depth32Float) {
            throw std::invalid_argument("A render texture's depth format must be Depth32Float, or Undefined for none");
        }
        if (!desc.extraColorFormats.empty()) {
            if (depthOnly || desc.cube || desc.samples != 1) throw std::invalid_argument("Extra colour images need a colour image, one sample and no cube");
            if (desc.extraColorFormats.size() > maxExtraColorAttachments) throw std::invalid_argument("A render texture has at most " + std::to_string(maxExtraColorAttachments) + " extra colour images");
            for (const Format format : desc.extraColorFormats) {
                if (format != Format::Rgba16Float && format != Format::Rg16Float && format != Format::Rgba8Unorm) throw std::invalid_argument("An extra colour image must be Rgba16Float, Rg16Float or Rgba8Unorm");
            }
        }
        if ((device.sampleCounts() & desc.samples) == 0 || (desc.samples & (desc.samples - 1)) != 0) {
            throw std::invalid_argument("This GPU cannot anti-alias with " + std::to_string(desc.samples) + " samples");
        }

        if (desc.cube) {
            if (depthOnly || desc.depthFormat != Format::Undefined || desc.samples != 1) throw std::invalid_argument("A cube texture needs a colour format, one sample and no depth");
            if (desc.extent.width != desc.extent.height) throw std::invalid_argument("The faces of a cube texture are square");
        }
        if (desc.mipLevels == 0 || desc.mipLevels > fullMipChain(desc.extent.width, desc.extent.height)) {
            throw std::invalid_argument("A render texture cannot have more mip levels than a full chain");
        }
        if (desc.mipLevels > 1 && !desc.cube) throw std::invalid_argument("Only a cube texture has mip levels");

        const VkExtent2D size{desc.extent.width, desc.extent.height};
        const VkFormat color = toVk(desc.colorFormat);
        const auto sampleFlag = static_cast<VkSampleCountFlagBits>(desc.samples); // the flag values are the counts
        if (!depthOnly) {
            color_ = std::make_unique<Image>(allocator, device, ImageInfo{
                size, color, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, desc.mipLevels,
                VK_SAMPLE_COUNT_1_BIT, desc.cube ? 6u : 1u, desc.cube});
            if (desc.cube) {
                // One 2D view for every face and mip level: a pass draws into exactly one of them.
                for (uint32_t face = 0; face < 6; ++face) {
                    for (uint32_t mip = 0; mip < desc.mipLevels; ++mip) {
                        VkImageViewCreateInfo viewInfo{};
                        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                        viewInfo.image = color_->handle();
                        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
                        viewInfo.format = color;
                        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, face, 1};
                        VkImageView view = VK_NULL_HANDLE;
                        LENS_VK_CHECK(vkCreateImageView(device_, &viewInfo, nullptr, &view));
                        faceViews_.push_back(view);
                    }
                }
            }
        }
        for (const Format format : desc.extraColorFormats) {
            extra_.push_back(std::make_unique<Image>(allocator, device, ImageInfo{size, toVk(format), VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                                                               VK_SAMPLE_COUNT_1_BIT}));
        }
        if (desc.samples > 1) {
            multisampled_ = std::make_unique<Image>(allocator, device, ImageInfo{
                size, color, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, sampleFlag});
        }
        if (desc.depthFormat != Format::Undefined) {
            // A depth texture is read by shaders, so its depth image can be sampled.
            const VkImageUsageFlags sampled = depthOnly ? VK_IMAGE_USAGE_SAMPLED_BIT : 0;
            depth_ = std::make_unique<Image>(allocator, device, ImageInfo{
                size, toVk(desc.depthFormat), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | sampled, VK_IMAGE_ASPECT_DEPTH_BIT, 1, sampleFlag});
        }

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = filterOf(desc.sampler.filter);
        samplerInfo.minFilter = filterOf(desc.sampler.filter);
        samplerInfo.mipmapMode = desc.mipLevels > 1 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.addressModeU = addressOf(desc.sampler.wrapU);
        samplerInfo.addressModeV = addressOf(desc.sampler.wrapV);
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.maxAnisotropy = 1.0f;
        samplerInfo.maxLod = static_cast<float>(desc.mipLevels); // every level (a shader picks one with a number between them)
        LENS_VK_CHECK(vkCreateSampler(device_, &samplerInfo, nullptr, &sampler_));
    }

    VulkanRenderTexture::~VulkanRenderTexture()
    {
        for (const VkImageView view : faceViews_) vkDestroyImageView(device_, view, nullptr);
        if (sampler_ != VK_NULL_HANDLE) vkDestroySampler(device_, sampler_, nullptr);
    }

} // Lens::Rhi::Vulkan
