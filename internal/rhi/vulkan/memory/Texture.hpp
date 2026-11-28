#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include "rhi/Resources.hpp"
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/memory/Image.hpp"
#include <memory>
#include <span>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // An image shaders can read, plus the sampler that says how it is filtered when it is stretched or shrunk.
    class Texture : Immovable {
    public:
        // Pixels are 8-bit red, green, blue, alpha. Colour textures use an sRGB format so the GPU converts
        // them to linear values before lighting is calculated. `mipLevels` is how many mip levels to create (at
        // least 1, at most Rhi::fullMipChain); the smaller ones are generated from the picture on the GPU.
        Texture(const Allocator& allocator, const Device& device, const ImageData& pixels, VkFormat format,
                uint32_t mipLevels, const Rhi::SamplerDesc& sampler);
        // A texture of a block-compressed format whose mip levels are all given: `data` holds them one after the other, level 0 first, `levelSizes` says how many bytes each is. Nothing is
        // generated: the GPU cannot shrink a compressed picture.
        Texture(const Allocator& allocator, const Device& device, std::span<const uint8_t> data, VkFormat format, VkExtent2D extent,
                const std::vector<uint64_t>& levelSizes, const Rhi::SamplerDesc& sampler);
        ~Texture();

        [[nodiscard]] VkImageView view() const noexcept { return image_->view(); }
        [[nodiscard]] VkSampler sampler() const noexcept { return sampler_; }
        // The number of mip levels the texture has (1 if the format cannot be shrunk by the GPU).
        [[nodiscard]] uint32_t mipLevels() const noexcept { return mipLevels_; }

        // Makes the sampler again, for example after the device's anisotropy ceiling changed. The GPU must not be
        // using the old sampler: wait for it to be idle first. Descriptors that point to the old sampler are stale.
        void rebuildSampler(const Device& device);

    private:
        void generateMipmaps(VkCommandBuffer commandBuffer, VkExtent2D extent) const;
        [[nodiscard]] VkSampler createSampler(const Device& device) const;

        VkDevice device_;
        uint32_t mipLevels_;
        std::unique_ptr<Image> image_;
        Rhi::SamplerDesc requested_; // what the texture asked for; the device may limit it
        VkSampler sampler_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
