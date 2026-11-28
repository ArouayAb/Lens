#include "engine/post/DofPass.hpp"

#include <algorithm>
#include <stdexcept>

namespace Lens::Internal {

    DofPass::DofPass(Rhi::Device& device) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        Rhi::PipelineDesc desc;
        desc.shader = "dof";
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true;
        desc.bindGroupLayouts = {layout_.get()};
        desc.pushConstantSize = sizeof(Push);
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;
        pipeline_ = device.createPipeline(desc);
    }

    float DofPass::strengthFor(float aperture, uint32_t pictureHeight)
    {
        return static_cast<float>(pictureHeight) / (20.0f * std::max(aperture, 1.0f));
    }

    void DofPass::setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals)
    {
        device_.waitIdle(); // frames in flight still read the old image and group
        Rhi::RenderTextureDesc desc;
        desc.extent = scene.extent();
        desc.colorFormat = Rhi::Format::Rgba16Float;
        blurred_ = device_.createRenderTexture(desc);
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, &scene}, {1, nullptr, &depthNormals}};
        group_ = device_.createBindGroup(*layout_, entries);
        bytes_ = static_cast<uint64_t>(desc.extent.width) * desc.extent.height * 8;
    }

    const Rhi::RenderTexture& DofPass::result() const
    {
        if (!blurred_) throw std::logic_error("DofPass::result needs setSource first");
        return *blurred_;
    }

    void DofPass::record(Rhi::CommandList& commandList, const View& view, uint32_t pictureHeight)
    {
        if (!blurred_) throw std::logic_error("DofPass::record needs setSource first");
        const Push push{view.focusDistance, strengthFor(view.aperture, pictureHeight), view.maxBlur, 0.0f};
        commandList.beginRegion("Depth of field");
        commandList.beginRendering(*blurred_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *group_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();
        commandList.endRegion();
    }

} // Lens::Internal
