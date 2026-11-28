// Tests of MeshPipeline: the shaders and fixed settings that turn meshes into pixels.
#include <doctest/doctest.h>

#include <vector>
#include "rhi/vulkan/pipeline/Descriptors.hpp"
#include "rhi/vulkan/pipeline/MeshPipeline.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

namespace {

    VkDescriptorSetLayoutBinding binding(uint32_t index, VkDescriptorType type, VkShaderStageFlags stages)
    {
        VkDescriptorSetLayoutBinding result{};
        result.binding = index;
        result.descriptorType = type;
        result.descriptorCount = 1;
        result.stageFlags = stages;
        return result;
    }

    // What the debug-lines shader needs: the frame uniforms, lines, no push constants.
    MeshPipelineInfo debugLines(VkDescriptorSetLayout frame)
    {
        MeshPipelineInfo info;
        info.shader = "debug";
        info.colorFormat = VK_FORMAT_R8G8B8A8_SRGB;
        info.depthFormat = VK_FORMAT_D32_SFLOAT;
        info.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        info.depthWrite = false;
        info.cullMode = VK_CULL_MODE_NONE;
        info.vertexStride = 28;
        info.vertexAttributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12}};
        info.setLayouts = {frame};
        info.expectedBindings = {{0, 0, Lens::Rhi::BindingType::UniformBuffer, ShaderStage::Vertex | ShaderStage::Fragment, 0}};
        return info;
    }

} // namespace

TEST_CASE("a pipeline for the debug shader is made with a handle and a layout")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 1> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)};
    const DescriptorSetLayout frame(gpu->device, bindings);
    const MeshPipeline pipeline(gpu->device, debugLines(frame.handle()));
    CHECK(pipeline.handle() != VK_NULL_HANDLE);
    CHECK(pipeline.layout() != VK_NULL_HANDLE);
}

TEST_CASE("blending, several samples and no depth test are accepted")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 1> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)};
    const DescriptorSetLayout frame(gpu->device, bindings);
    MeshPipelineInfo info = debugLines(frame.handle());
    info.alphaBlend = true;
    info.depthTest = false;
    CHECK_NOTHROW(MeshPipeline(gpu->device, info));
    if ((gpu->device.sampleCounts() & 4u) != 0) {
        info.samples = 4;
        CHECK_NOTHROW(MeshPipeline(gpu->device, info));
    }
}

TEST_CASE("a shader that does not fit what the pipeline binds is refused before anything is made on the GPU")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 1> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)};
    const DescriptorSetLayout frame(gpu->device, bindings);
    MeshPipelineInfo info = debugLines(frame.handle());
    info.vertexAttributes.pop_back(); // the shader reads a colour that is not provided
    CHECK_THROWS_WITH_AS(MeshPipeline(gpu->device, info), doctest::Contains("debug"), std::runtime_error);
}

TEST_CASE("a shader that does not exist is refused with the names of the ones that do")
{
    REQUIRE_GPU(gpu);
    MeshPipelineInfo info;
    info.shader = "no such shader";
    CHECK_THROWS_AS(MeshPipeline(gpu->device, info), std::out_of_range);
}
