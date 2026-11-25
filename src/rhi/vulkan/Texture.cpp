#include <lens/rhi/vulkan/Texture.hpp>

#include <stdexcept>
#include <lens/rhi/vulkan/Barriers.hpp>
#include <lens/rhi/vulkan/Buffer.hpp>

namespace Lens::Rhi::Vulkan {

    Texture::Texture(const Allocator& allocator, const Device& device, const ImageData& pixels, VkFormat format) :
        device_(device.handle())
    {
        if (pixels.pixels.size() != static_cast<size_t>(pixels.width) * pixels.height * 4) {
            throw std::invalid_argument("Texture expects 4 bytes per pixel");
        }

        image_ = std::make_unique<Image>(allocator, device, ImageInfo{
            {pixels.width, pixels.height}, format,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT});

        // The pixels travel CPU -> staging buffer -> image, and the image changes layout on the way.
        Buffer staging(allocator, pixels.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::HostWritable);
        staging.write(pixels.pixels.data(), pixels.pixels.size());

        device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            transitionImage(commandBuffer, {
                image_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT});

            VkBufferImageCopy region{};
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.layerCount = 1;
            region.imageExtent = {pixels.width, pixels.height, 1};
            vkCmdCopyBufferToImage(commandBuffer, staging.handle(), image_->handle(),
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

            transitionImage(commandBuffer, {
                image_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT});
        });

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.maxLod = 0.0f; // no mipmaps yet
        LENS_VK_CHECK(vkCreateSampler(device_, &samplerInfo, nullptr, &sampler_));
    }

    Texture::~Texture()
    {
        vkDestroySampler(device_, sampler_, nullptr);
    }

} // Lens::Rhi::Vulkan
