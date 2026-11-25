#pragma once

#include <vulkan/vulkan_core.h>
#include "VkUtils.hpp"

namespace Lens {

    // The connection between the application and the Vulkan library.
    class Instance : Immovable {
    public:
        Instance();
        ~Instance();

        [[nodiscard]] VkInstance handle() const noexcept { return instance_; }

    private:
        VkInstance instance_{VK_NULL_HANDLE};
    };

} // Lens
