#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/core/Immovable.hpp>
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/pipeline/ShaderReflection.hpp"
#include <string>
#include <vector>

namespace Lens::Rhi::Vulkan {

    struct MeshPipelineInfo {
        std::string shader;                              // base name: "mesh" loads mesh.vert.spv and mesh.frag.spv
        VkFormat colorFormat{VK_FORMAT_UNDEFINED};
        std::vector<VkFormat> extraColorFormats;         // the outputs after the first
        VkFormat depthFormat{VK_FORMAT_UNDEFINED};
        bool depthTest{true};
        bool depthWrite{true};
        VkPrimitiveTopology topology{VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        VkCullModeFlags cullMode{VK_CULL_MODE_BACK_BIT};
        // The layout of one vertex. Empty `attributes` means Lens::Vertex (position, normal, uv, tangent).
        uint32_t vertexStride{0};
        std::vector<VkVertexInputAttributeDescription> vertexAttributes;
        bool noVertexInput{false}; // no vertex buffer at all: the vertex shader makes its own positions
        // Per-instance data, in a second binding (1) that advances once for each instance. Empty `instanceAttributes`: none.
        uint32_t instanceStride{0};
        std::vector<VkVertexInputAttributeDescription> instanceAttributes;
        bool alphaBlend{false};
        bool additiveBlend{false};
        uint32_t samples{1};      // anti-aliasing: must equal the target's
        std::vector<VkDescriptorSetLayout> setLayouts;   // index = set number in the shader
        std::vector<ExpectedBinding> expectedBindings;   // what the pipeline binds, for checking the shaders
        uint32_t pushConstantSize{0};
        VkShaderStageFlags pushConstantStages{VK_SHADER_STAGE_VERTEX_BIT};
    };

    // The shaders and fixed settings that turn indexed Lens::Vertex meshes into lit, textured pixels.
    // It draws with "dynamic rendering": it is told the attachment formats instead of using a render pass object.
    class MeshPipeline : Immovable {
    public:
        MeshPipeline(const Device& device, const MeshPipelineInfo& info);
        ~MeshPipeline();

        [[nodiscard]] VkPipeline handle() const noexcept { return pipeline_; }
        [[nodiscard]] VkPipelineLayout layout() const noexcept { return layout_; }

    private:
        VkDevice device_;
        VkPipelineLayout layout_{VK_NULL_HANDLE};
        VkPipeline pipeline_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan
