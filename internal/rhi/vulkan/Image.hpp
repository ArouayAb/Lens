#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <lens/core/Immovable.hpp>
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/Device.hpp"

VK_DEFINE_HANDLE(VmaAllocation)

namespace Lens::Rhi::Vulkan {

    struct ImageInfo {
        VkExtent2D extent{};
        VkFormat format{VK_FORMAT_UNDEFINED};
        VkImageUsageFlags usage{0};
        VkImageAspectFlags aspect{VK_IMAGE_ASPECT_COLOR_BIT};
        uint32_t mipLevels{1};
        VkSampleCountFlagBits samples{VK_SAMPLE_COUNT_1_BIT};
        uint32_t arrayLayers{1};
        bool cube{false}; // six layers that make a cube: the default view is a cube view
    };

    // A 2D image in GPU memory together with a view of it (how shaders and attachments see the image).
    class Image : Immovable {
    public:
        Image(const Allocator& allocator, const Device& device, const ImageInfo& info);
        ~Image();

        [[nodiscard]] VkImage handle() const noexcept { return image_; }
        [[nodiscard]] VkImageView view() const noexcept { return view_; }
        [[nodiscard]] VkFormat format() const noexcept { return format_; }
        [[nodiscard]] VkExtent2D extent() const noexcept { return extent_; }
        [[nodiscard]] VkImageAspectFlags aspect() const noexcept { return aspect_; }

    private:
        VmaAllocator allocator_;
        VkDevice device_;
        VkImage image_{VK_NULL_HANDLE};
        VmaAllocation allocation_{nullptr};
        VkImageView view_{VK_NULL_HANDLE};
        VkFormat format_;
        VkExtent2D extent_;
        VkImageAspectFlags aspect_;
    };

} // Lens::Rhi::Vulkan
