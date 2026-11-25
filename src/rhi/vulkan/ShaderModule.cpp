#include <lens/rhi/vulkan/ShaderModule.hpp>

#include <lens/rhi/vulkan/Spirv.hpp>

namespace Lens::Rhi::Vulkan {

    ShaderModule::ShaderModule(const Device& device, const std::filesystem::path& spirvPath) : device_(device.handle())
    {
        const std::vector<uint32_t> code = utils::readSpirv(spirvPath);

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
