#pragma once

#include <vulkan/vulkan_core.h>
#include <glm/glm.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/rhi/vulkan/Device.hpp>

namespace Lens::Rhi::Vulkan {

    // Data that is the same for every object in a frame. Must match `FrameData` in mesh.vert / mesh.frag.
    struct FrameUniforms {
        glm::mat4 view;
        glm::mat4 projection;
        glm::vec4 lightDirection; // direction the light travels; w is unused
    };

    // Data that changes per object, sent with the draw call. Must match `Push` in mesh.vert.
    struct MeshPushConstants {
        glm::mat4 model;
    };

    struct MeshPipelineInfo {
        VkFormat colorFormat{VK_FORMAT_UNDEFINED};
        VkFormat depthFormat{VK_FORMAT_UNDEFINED};
        VkDescriptorSetLayout frameLayout{VK_NULL_HANDLE};    // set 0: per-frame uniforms
        VkDescriptorSetLayout materialLayout{VK_NULL_HANDLE}; // set 1: the texture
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
