#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#include <vk_mem_alloc.h>
#include "util/Log.hpp"

#include "rhi/vulkan/Image.hpp"

namespace Lens::Rhi::Vulkan {

    Image::Image(const Allocator& allocator, const Device& device, const ImageInfo& info) :
        allocator_(allocator.handle()),
        device_(device.handle()),
        format_(info.format),
        extent_(info.extent),
        aspect_(info.aspect)
    {
        LENS_LOG_BEGIN(debug, "Image::Image", allocator, device, info);
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = info.format;
        imageInfo.extent = {info.extent.width, info.extent.height, 1};
        imageInfo.mipLevels = info.mipLevels;
        imageInfo.arrayLayers = info.arrayLayers;
        if (info.cube) imageInfo.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        imageInfo.samples = info.samples;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL; // the GPU picks the memory layout that is fastest for it
        imageInfo.usage = info.usage;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        LENS_VK_CHECK(vmaCreateImage(allocator_, &imageInfo, &allocInfo, &image_, &allocation_, nullptr));

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image_;
        viewInfo.viewType = info.cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = info.format;
        viewInfo.subresourceRange.aspectMask = info.aspect;
        viewInfo.subresourceRange.levelCount = info.mipLevels;
        viewInfo.subresourceRange.layerCount = info.arrayLayers;
        const VkResult result = vkCreateImageView(device_, &viewInfo, nullptr, &view_);
        if (result != VK_SUCCESS) {
            vmaDestroyImage(allocator_, image_, allocation_); // the destructor does not run when the constructor throws
            check(result, "vkCreateImageView");
        }
        LENS_LOG_END(debug, "Image::Image");
    }

    Image::~Image()
    {
        LENS_LOG_BEGIN(debug, "Image::~Image");
        vkDestroyImageView(device_, view_, nullptr);
        vmaDestroyImage(allocator_, image_, allocation_);
        LENS_LOG_END(debug, "Image::~Image");
    }

} // Lens::Rhi::Vulkan
