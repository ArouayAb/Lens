#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include "rhi/Resources.hpp"
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/Image.hpp"
#include <memory>

namespace Lens::Rhi::Vulkan {

    // An image shaders can read, plus the sampler that says how it is filtered when it is stretched or shrunk.
    class Texture : Immovable {
    public:
        // Pixels are 8-bit red, green, blue, alpha. Colour textures use an sRGB format so the GPU converts
        // them to linear values before lighting is calculated. `mipLevels` is how many mip levels to create (at
        // least 1, at most Rhi::fullMipChain); the smaller ones are generated from the picture on the GPU.
        Texture(const Allocator& allocator, const Device& device, const ImageData& pixels, VkFormat format,
                uint32_t mipLevels, const Rhi::SamplerDesc& sampler);
        ~Texture();

        [[nodiscard]] VkImageView view() const noexcept { return image_->view(); }
        [[nodiscard]] VkSampler sampler() const noexcept { return sampler_; }
        // The number of mip levels the texture has (1 if the format cannot be shrunk by the GPU).
        [[nodiscard]] uint32_t mipLevels() const noexcept { return mipLevels_; }

    private:
        void generateMipmaps(VkCommandBuffer commandBuffer, VkExtent2D extent) const;

        VkDevice device_;
        uint32_t mipLevels_;
        std::unique_ptr<Image> image_;
        VkSampler sampler_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
