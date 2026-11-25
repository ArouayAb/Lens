#pragma once

#include <vulkan/vulkan_core.h>
#include <source_location>

namespace Lens {

    // Base class for objects that own a Vulkan handle. Copying such an object would make two owners
    // destroy the same handle, so copying and moving are both forbidden.
    class Immovable {
    protected:
        Immovable() = default;
        ~Immovable() = default;

    public:
        Immovable(const Immovable&) = delete;
        Immovable& operator=(const Immovable&) = delete;
        Immovable(Immovable&&) = delete;
        Immovable& operator=(Immovable&&) = delete;
    };

    // "VK_ERROR_DEVICE_LOST" instead of the number -4.
    [[nodiscard]] const char* resultName(VkResult result) noexcept;

    // Throws std::runtime_error naming the failing call, the result and the source location.
    void check(VkResult result, const char* expression,
               std::source_location where = std::source_location::current());

} // Lens

// Wrap every Vulkan call that returns a VkResult: LENS_VK_CHECK(vkCreateBuffer(...));
#define LENS_VK_CHECK(expression) ::Lens::check((expression), #expression)
