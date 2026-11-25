#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // The connection between the application and the Vulkan library.
    class Instance : Immovable {
    public:
        // withSurface: enable the extensions needed to present to a window. Leave false for headless use.
        explicit Instance(bool withSurface = true);
        ~Instance();

        [[nodiscard]] VkInstance handle() const noexcept { return instance_; }
        // Whether VK_EXT_debug_utils is on. It is when validation is, and otherwise whenever the driver offers it: it lets capture tools
        // (RenderDoc, Xcode) show the names of the regions of a frame.
        [[nodiscard]] bool debugUtilsEnabled() const noexcept { return debugUtils_; }

    private:
        VkInstance instance_{VK_NULL_HANDLE};
        bool debugUtils_{false};
    };

} // Lens::Rhi::Vulkan
