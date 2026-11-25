#pragma once

#include <vulkan/vulkan_core.h>
#include <filesystem>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // A compiled shader (SPIR-V) loaded onto the GPU.
    class ShaderModule : Immovable {
    public:
        ShaderModule(const Device& device, const std::filesystem::path& spirvPath);
        ~ShaderModule();

        [[nodiscard]] VkShaderModule handle() const noexcept { return module_; }

    private:
        VkDevice device_;
        VkShaderModule module_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
