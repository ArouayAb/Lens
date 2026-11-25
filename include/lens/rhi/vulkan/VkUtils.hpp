#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/common/Immovable.hpp>
#include <source_location>

namespace Lens::Rhi::Vulkan {

    // "VK_ERROR_DEVICE_LOST" instead of the number -4.
    [[nodiscard]] const char* resultName(VkResult result) noexcept;

    // Throws std::runtime_error naming the failing call, the result and the source location.
    void check(VkResult result, const char* expression,
               std::source_location where = std::source_location::current());

} // Lens::Rhi::Vulkan

// Wrap every Vulkan call that returns a VkResult: LENS_VK_CHECK(vkCreateBuffer(...));
#define LENS_VK_CHECK(expression) ::Lens::Rhi::Vulkan::check((expression), #expression)
