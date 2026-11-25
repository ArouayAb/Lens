#include "rhi/vulkan/VulkanRenderTexture.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "rhi/vulkan/VkUtils.hpp"
#include "rhi/vulkan/VulkanResources.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkFilter filterOf(FilterMode mode)
        {
            LENS_LOG_BEGIN(trace, "filterOf", mode);
            LENS_RETURN(trace, "filterOf", mode == FilterMode::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
        }

        VkSamplerAddressMode addressOf(WrapMode mode)
        {
            LENS_LOG_BEGIN(trace, "addressOf", mode);
            switch (mode) {
                case WrapMode::Repeat: { LENS_LOG_END(trace, "addressOf", VK_SAMPLER_ADDRESS_MODE_REPEAT); return VK_SAMPLER_ADDRESS_MODE_REPEAT; }
                case WrapMode::ClampToEdge: { LENS_LOG_END(trace, "addressOf", VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE); return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; }
                case WrapMode::MirroredRepeat: { LENS_LOG_END(trace, "addressOf", VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT); return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT; }
            }
            { LENS_LOG_END(trace, "addressOf", VK_SAMPLER_ADDRESS_MODE_REPEAT); return VK_SAMPLER_ADDRESS_MODE_REPEAT; }
        }

    } // namespace

    VulkanRenderTexture::VulkanRenderTexture(const Allocator& allocator, const Device& device, const RenderTextureDesc& desc) :
        device_(device.handle()), desc_(desc)
    {
        LENS_LOG_BEGIN(debug, "VulkanRenderTexture::VulkanRenderTexture", allocator, device, desc);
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
        if ((device.sampleCounts() & desc.samples) == 0 || (desc.samples & (desc.samples - 1)) != 0) {
            throw std::invalid_argument("This GPU cannot anti-alias with " + std::to_string(desc.samples) + " samples");
        }

        const VkExtent2D size{desc.extent.width, desc.extent.height};
        const VkFormat color = toVk(desc.colorFormat);
        const auto sampleFlag = static_cast<VkSampleCountFlagBits>(desc.samples); // the flag values are the counts
        if (!depthOnly) {
            color_ = std::make_unique<Image>(allocator, device, ImageInfo{
                size, color, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT});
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
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST; // one level only
        samplerInfo.addressModeU = addressOf(desc.sampler.wrapU);
        samplerInfo.addressModeV = addressOf(desc.sampler.wrapV);
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.maxAnisotropy = 1.0f;
        samplerInfo.maxLod = 0.0f;
        LENS_VK_CHECK(vkCreateSampler(device_, &samplerInfo, nullptr, &sampler_));
        LENS_LOG_END(debug, "VulkanRenderTexture::VulkanRenderTexture");
    }

    VulkanRenderTexture::~VulkanRenderTexture()
    {
        LENS_LOG_BEGIN(debug, "VulkanRenderTexture::~VulkanRenderTexture");
        if (sampler_ != VK_NULL_HANDLE) vkDestroySampler(device_, sampler_, nullptr);
        LENS_LOG_END(debug, "VulkanRenderTexture::~VulkanRenderTexture");
    }

} // Lens::Rhi::Vulkan
