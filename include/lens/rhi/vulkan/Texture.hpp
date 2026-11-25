#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/common/Geometry.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Image.hpp>
#include <memory>

namespace Lens::Rhi::Vulkan {

    // An image shaders can read, plus the sampler that says how it is filtered when it is stretched or shrunk.
    class Texture : Immovable {
    public:
        // Pixels are 8-bit red, green, blue, alpha. Colour textures use an sRGB format so the GPU converts
        // them to linear values before lighting is calculated.
        Texture(const Allocator& allocator, const Device& device, const ImageData& pixels,
                VkFormat format = VK_FORMAT_R8G8B8A8_SRGB);
        ~Texture();

        [[nodiscard]] VkImageView view() const noexcept { return image_->view(); }
        [[nodiscard]] VkSampler sampler() const noexcept { return sampler_; }

    private:
        VkDevice device_;
        std::unique_ptr<Image> image_;
        VkSampler sampler_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
