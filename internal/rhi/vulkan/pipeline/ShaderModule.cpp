#include "rhi/vulkan/pipeline/ShaderModule.hpp"

namespace Lens::Rhi::Vulkan {

    ShaderModule::ShaderModule(const Device& device, std::span<const uint32_t> code) : device_(device.handle())
    {
        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = code.size() * sizeof(uint32_t);
        createInfo.pCode = code.data();
        LENS_VK_CHECK(vkCreateShaderModule(device_, &createInfo, nullptr, &module_));
    }

    ShaderModule::~ShaderModule()
    {
        vkDestroyShaderModule(device_, module_, nullptr);
    }

} // Lens::Rhi::Vulkan
