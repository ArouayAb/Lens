#include "rhi/vulkan/ShaderModule.hpp"
#include "util/Log.hpp"

namespace Lens::Rhi::Vulkan {

    ShaderModule::ShaderModule(const Device& device, std::span<const uint32_t> code) : device_(device.handle())
    {
        LENS_LOG_BEGIN(debug, "ShaderModule::ShaderModule", device, code);
        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = code.size() * sizeof(uint32_t);
        createInfo.pCode = code.data();
        LENS_VK_CHECK(vkCreateShaderModule(device_, &createInfo, nullptr, &module_));
        LENS_LOG_END(debug, "ShaderModule::ShaderModule");
    }

    ShaderModule::~ShaderModule()
    {
        LENS_LOG_BEGIN(debug, "ShaderModule::~ShaderModule");
        vkDestroyShaderModule(device_, module_, nullptr);
        LENS_LOG_END(debug, "ShaderModule::~ShaderModule");
    }

} // Lens::Rhi::Vulkan
