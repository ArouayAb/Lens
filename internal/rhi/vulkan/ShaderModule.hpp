#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <span>
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // A compiled shader (SPIR-V) loaded onto the GPU.
    class ShaderModule : Immovable {
    public:
        // `code` is the SPIR-V (see embeddedSpirv); it is copied to the GPU, so it need not outlive the constructor.
        ShaderModule(const Device& device, std::span<const uint32_t> code);
        ~ShaderModule();

        [[nodiscard]] VkShaderModule handle() const noexcept { return module_; }

    private:
        VkDevice device_;
        VkShaderModule module_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
