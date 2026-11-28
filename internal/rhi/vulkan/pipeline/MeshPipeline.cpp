#include "rhi/vulkan/pipeline/MeshPipeline.hpp"

#include <array>
#include <cstddef>
#include <lens/core/Geometry.hpp>
#include "rhi/vulkan/pipeline/EmbeddedShaders.hpp"
#include "rhi/vulkan/pipeline/ShaderModule.hpp"
#include "util/diagnostics/ScopeGuard.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        // How many numbers a vertex attribute of this format has.
        uint32_t componentsOf(VkFormat format)
        {
            switch (format) {
                case VK_FORMAT_R32_SFLOAT: return 1;
                case VK_FORMAT_R32G32_SFLOAT: return 2;
                case VK_FORMAT_R32G32B32_SFLOAT: return 3;
                case VK_FORMAT_R32G32B32A32_SFLOAT:
                case VK_FORMAT_R8G8B8A8_UNORM: return 4;
                default: return 0;
            }
        }

        // How one vertex is laid out in memory. By default that is Lens::Vertex, matching the `in` variables of mesh.vert.
        struct VertexLayout {
            VkVertexInputBindingDescription binding{};
            std::vector<VkVertexInputAttributeDescription> attributes;
            VkVertexInputBindingDescription instanceBinding{}; // binding 1, when there are instance attributes
            bool instanced{false};
        };

        VertexLayout vertexLayoutOf(const MeshPipelineInfo& info)
        {
            VertexLayout layout;
            layout.binding.binding = 0;
            layout.binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            layout.attributes = info.vertexAttributes;
            if (info.noVertexInput) {
                layout.attributes.clear(); // the shader reads no vertex inputs
            } else if (layout.attributes.empty()) {
                layout.binding.stride = sizeof(Vertex);
                layout.attributes = {
                    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, position))},
                    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, normal))},
                    {2, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, uv))},
                    {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, tangent))},
                };
            } else {
                layout.binding.stride = info.vertexStride;
            }
            if (!info.instanceAttributes.empty()) {
                layout.instanced = true;
                layout.instanceBinding.binding = 1;
                layout.instanceBinding.stride = info.instanceStride;
                layout.instanceBinding.inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
                for (VkVertexInputAttributeDescription attribute : info.instanceAttributes) {
                    attribute.binding = 1;
                    layout.attributes.push_back(attribute);
                }
            }
            return layout;
        }

        VkPipelineColorBlendAttachmentState blendAttachmentOf(bool alphaBlend, bool additiveBlend)
        {
            VkPipelineColorBlendAttachmentState attachment{};
            attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
            if (alphaBlend) {
                // New pixel * its alpha + what is there * (1 - alpha).
                attachment.blendEnable = VK_TRUE;
                attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.colorBlendOp = VK_BLEND_OP_ADD;
                attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                attachment.alphaBlendOp = VK_BLEND_OP_ADD;
            } else if (additiveBlend) {
                // New pixel * its alpha + what is there.
                attachment.blendEnable = VK_TRUE;
                attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                attachment.colorBlendOp = VK_BLEND_OP_ADD;
                attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                attachment.alphaBlendOp = VK_BLEND_OP_ADD;
            }
            return attachment;
        }

        // The resources the shaders can reach: the descriptor sets and the push constants.
        VkPipelineLayout createPipelineLayout(VkDevice device, const MeshPipelineInfo& info)
        {
            VkPushConstantRange pushRange{};
            pushRange.stageFlags = info.pushConstantStages;
            pushRange.size = info.pushConstantSize;

            VkPipelineLayoutCreateInfo layoutInfo{};
            layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            layoutInfo.setLayoutCount = static_cast<uint32_t>(info.setLayouts.size());
            layoutInfo.pSetLayouts = info.setLayouts.data();
            layoutInfo.pushConstantRangeCount = info.pushConstantSize > 0 ? 1u : 0u;
            layoutInfo.pPushConstantRanges = &pushRange;
            VkPipelineLayout layout = VK_NULL_HANDLE;
            LENS_VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout));
            return layout;
        }

    } // namespace

    MeshPipeline::MeshPipeline(const Device& device, const MeshPipelineInfo& info) : device_(device.handle())
    {
        // The shaders are compiled into the library; `info.shader` is their logical name ("mesh").
        const std::string shaderName = info.shader;
        const std::vector<uint32_t> vertexCode = embeddedSpirv(shaderName + ".vert");
        const std::vector<uint32_t> fragmentCode = embeddedSpirv(shaderName + ".frag");

        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].pName = "main";

        const VertexLayout vertexLayout = vertexLayoutOf(info);

        // Before anything is made on the GPU: do the shaders fit what we are about to give them?
        ShaderInterface expected;
        for (const VkVertexInputAttributeDescription& attribute : vertexLayout.attributes) {
            expected.vertexInputs.push_back({attribute.location, componentsOf(attribute.format)});
        }
        expected.bindings = info.expectedBindings;
        expected.pushConstantSize = info.pushConstantSize;
        validateShaderInterface(shaderName, vertexCode, fragmentCode, expected);

        const ShaderModule vertexShader(device, vertexCode);
        const ShaderModule fragmentShader(device, fragmentCode);
        stages[0].module = vertexShader.handle();
        stages[1].module = fragmentShader.handle();

        const std::array<VkVertexInputBindingDescription, 2> bindings{vertexLayout.binding, vertexLayout.instanceBinding};
        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        // The vertex buffer is binding 0 (none when the shader makes its own positions); the per-instance buffer, when there is one, is binding 1.
        vertexInput.vertexBindingDescriptionCount = (info.noVertexInput ? 0u : 1u) + (vertexLayout.instanced ? 1u : 0u);
        vertexInput.pVertexBindingDescriptions = info.noVertexInput && vertexLayout.instanced ? &bindings[1] : bindings.data();
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexLayout.attributes.size());
        vertexInput.pVertexAttributeDescriptions = vertexLayout.attributes.data();

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = info.topology;

        // Viewport and scissor are dynamic state: they are set every frame in the command buffer.
        VkPipelineViewportStateCreateInfo viewport{};
        viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = info.cullMode; // back-face culling skips triangles that face away from the camera
        // Our projection flips Y (see Camera), which also flips the winding seen on screen.
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = static_cast<VkSampleCountFlagBits>(info.samples); // the flag values are the counts

        // Keep a fragment only if it is closer to the camera than what is already in the depth buffer.
        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = info.depthTest ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = (info.depthTest && info.depthWrite) ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

        const VkPipelineColorBlendAttachmentState blendAttachment = blendAttachmentOf(info.alphaBlend, info.additiveBlend);
        VkPipelineColorBlendStateCreateInfo colorBlend{};
        colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        const bool hasColor = info.colorFormat != VK_FORMAT_UNDEFINED; // a depth-only pipeline (shadow maps) writes no colour
        // The outputs after the first are written as they are (no blending), whatever the first does.
        std::vector<VkPipelineColorBlendAttachmentState> blendAttachments(hasColor ? 1 + info.extraColorFormats.size() : 0, blendAttachmentOf(false, false));
        if (hasColor) blendAttachments[0] = blendAttachment;
        colorBlend.attachmentCount = static_cast<uint32_t>(blendAttachments.size());
        colorBlend.pAttachments = blendAttachments.data();

        const std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        layout_ = createPipelineLayout(device_, info);
        const auto rollback = Internal::onFailure([&] { vkDestroyPipelineLayout(device_, layout_, nullptr); }); // the destructor does not run when the constructor throws

        // Dynamic rendering: describe the attachment formats here instead of referring to a render pass.
        VkPipelineRenderingCreateInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        std::vector<VkFormat> colorFormats;
        if (hasColor) {
            colorFormats.push_back(info.colorFormat);
            colorFormats.insert(colorFormats.end(), info.extraColorFormats.begin(), info.extraColorFormats.end());
        }
        rendering.colorAttachmentCount = static_cast<uint32_t>(colorFormats.size());
        rendering.pColorAttachmentFormats = colorFormats.data();
        rendering.depthAttachmentFormat = info.depthFormat;

        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.pNext = &rendering;
        pipelineInfo.stageCount = static_cast<uint32_t>(stages.size());
        pipelineInfo.pStages = stages.data();
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewport;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlend;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = layout_;

        check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline_), "vkCreateGraphicsPipelines");
    }

    MeshPipeline::~MeshPipeline()
    {
        vkDestroyPipeline(device_, pipeline_, nullptr);
        vkDestroyPipelineLayout(device_, layout_, nullptr);
    }

} // Lens::Rhi::Vulkan
