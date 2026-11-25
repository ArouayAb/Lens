#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // The connection between the application and the Vulkan library.
    class Instance : Immovable {
    public:
        // withSurface: enable the extensions needed to present to a window. Leave false for headless use.
        explicit Instance(bool withSurface = true);
        ~Instance();

        [[nodiscard]] VkInstance handle() const noexcept { return instance_; }

    private:
        VkInstance instance_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
