#include "rhi/vulkan/memory/Texture.hpp"

#include <algorithm>
#include <stdexcept>
#include "rhi/vulkan/commands/Barriers.hpp"
#include "rhi/vulkan/memory/Buffer.hpp"
#include "util/files/Pixels.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkFilter toVk(FilterMode mode)
        {
            return mode == FilterMode::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        }

        VkSamplerAddressMode toVk(WrapMode mode)
        {
            switch (mode) {
                case WrapMode::Repeat: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
                case WrapMode::ClampToEdge: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                case WrapMode::MirroredRepeat: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            }
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }

    } // namespace

    Texture::Texture(const Allocator& allocator, const Device& device, const ImageData& pixels, VkFormat format,
                     uint32_t mipLevels, const Rhi::SamplerDesc& sampler) :
        device_(device.handle()),
        mipLevels_(mipLevels),
        requested_(sampler)
    {
        if (pixels.pixels.size() != Internal::rgbaByteCount(pixels.width, pixels.height)) {
            throw std::invalid_argument("Texture expects 4 bytes per pixel");
        }
        // Mip levels are made by shrinking the picture with the GPU; a format that cannot be shrunk keeps its one level.
        if (mipLevels_ == 0 || (mipLevels_ > 1 && !device.canGenerateMipmaps(format))) {
            mipLevels_ = 1;
        }

        VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (mipLevels_ > 1) {
            usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // each level is the source of the next one
        }
        const VkExtent2D extent{pixels.width, pixels.height};
        image_ = std::make_unique<Image>(allocator, device, ImageInfo{extent, format, usage, VK_IMAGE_ASPECT_COLOR_BIT, mipLevels_});

        // The pixels travel CPU -> staging buffer -> image, and the image changes layout on the way.
        Buffer staging(allocator, pixels.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::HostWritable);
        staging.write(pixels.pixels.data(), pixels.pixels.size());

        device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            // Every level becomes a copy/blit destination first.
            transitionImage(commandBuffer, {
                image_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                0, mipLevels_});

            VkBufferImageCopy region{};
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.layerCount = 1;
            region.imageExtent = {pixels.width, pixels.height, 1};
            vkCmdCopyBufferToImage(commandBuffer, staging.handle(), image_->handle(),
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

            generateMipmaps(commandBuffer, extent);
        });

        sampler_ = createSampler(device);
    }

    Texture::Texture(const Allocator& allocator, const Device& device, std::span<const uint8_t> data, VkFormat format, VkExtent2D extent,
                     const std::vector<uint64_t>& levelSizes, const Rhi::SamplerDesc& sampler) :
        device_(device.handle()),
        mipLevels_(static_cast<uint32_t>(levelSizes.size())),
        requested_(sampler)
    {
        image_ = std::make_unique<Image>(allocator, device, ImageInfo{extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, mipLevels_});

        Buffer staging(allocator, data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::HostWritable);
        staging.write(data.data(), data.size());

        device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            transitionImage(commandBuffer, {
                image_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                0, mipLevels_});

            // One copy for every level, from where it starts in the staging buffer.
            std::vector<VkBufferImageCopy> regions;
            regions.reserve(levelSizes.size());
            uint64_t offset = 0;
            uint32_t width = extent.width;
            uint32_t height = extent.height;
            for (uint32_t level = 0; level < mipLevels_; ++level) {
                VkBufferImageCopy region{};
                region.bufferOffset = offset;
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
                region.imageExtent = {width, height, 1};
                regions.push_back(region);
                offset += levelSizes[level];
                width = std::max(width / 2, 1u);
                height = std::max(height / 2, 1u);
            }
            vkCmdCopyBufferToImage(commandBuffer, staging.handle(), image_->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());

            transitionImage(commandBuffer, {
                image_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                0, mipLevels_});
        });

        sampler_ = createSampler(device);
    }

    VkSampler Texture::createSampler(const Device& device) const
    {
        const Rhi::SamplerDesc& sampler = requested_;
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = toVk(sampler.filter);
        samplerInfo.minFilter = toVk(sampler.filter);
        samplerInfo.mipmapMode = sampler.mipFilter == FilterMode::Nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.addressModeU = toVk(sampler.wrapU);
        samplerInfo.addressModeV = toVk(sampler.wrapV);
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        // Anisotropic filtering takes several samples along the direction a surface is stretched in, which keeps
        // textures sharp at grazing angles. It needs linear filtering, and is limited by the GPU and by the ceiling.
        const float anisotropy = std::min({sampler.anisotropy, device.maxSamplerAnisotropy(), device.anisotropyCeiling()});
        samplerInfo.anisotropyEnable = (anisotropy > 1.0f && sampler.filter == FilterMode::Linear) ? VK_TRUE : VK_FALSE;
        samplerInfo.maxAnisotropy = std::max(anisotropy, 1.0f);
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = static_cast<float>(mipLevels_); // use every level
        VkSampler created = VK_NULL_HANDLE;
        LENS_VK_CHECK(vkCreateSampler(device_, &samplerInfo, nullptr, &created));
        return created;
    }

    void Texture::rebuildSampler(const Device& device)
    {
        const VkSampler fresh = createSampler(device);
        vkDestroySampler(device_, sampler_, nullptr);
        sampler_ = fresh;
    }

    // Fills mip levels 1.. by shrinking each level into the next one, and leaves every level readable by shaders.
    // Level 0 has just been written by a copy.
    void Texture::generateMipmaps(VkCommandBuffer commandBuffer, VkExtent2D extent) const
    {
        const VkImage image = image_->handle();
        auto width = static_cast<int32_t>(extent.width);
        auto height = static_cast<int32_t>(extent.height);

        for (uint32_t level = 1; level < mipLevels_; ++level) {
            // The level that was just written becomes the source of the next blit...
            transitionImage(commandBuffer, {
                image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                level - 1, 1});

            const int32_t nextWidth = std::max(width / 2, 1);
            const int32_t nextHeight = std::max(height / 2, 1);

            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
            blit.srcOffsets[1] = {width, height, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
            blit.dstOffsets[1] = {nextWidth, nextHeight, 1};
            vkCmdBlitImage(commandBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

            // ...and is finished: from now on only shaders read it.
            transitionImage(commandBuffer, {
                image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                level - 1, 1});

            width = nextWidth;
            height = nextHeight;
        }

        // The last level was only written, never read by a blit.
        transitionImage(commandBuffer, {
            image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            mipLevels_ - 1, 1});
    }

    Texture::~Texture()
    {
        vkDestroySampler(device_, sampler_, nullptr);
    }

} // Lens::Rhi::Vulkan
