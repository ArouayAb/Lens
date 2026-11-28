#include "engine/screenspace/SsrPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    SsrPass::SsrPass(Rhi::Device& device) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        Rhi::PipelineDesc desc;
        desc.shader = "ssr";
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

    void SsrPass::setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals)
    {
        device_.waitIdle(); // frames in flight still read the old image and group
        Rhi::RenderTextureDesc desc;
        desc.extent = scene.extent();
        desc.colorFormat = Rhi::Format::Rgba16Float;
        reflections_ = device_.createRenderTexture(desc);
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, &scene}, {1, nullptr, &depthNormals}};
        group_ = device_.createBindGroup(*layout_, entries);
        bytes_ = static_cast<uint64_t>(desc.extent.width) * desc.extent.height * 8;
    }

    const Rhi::RenderTexture& SsrPass::result() const
    {
        if (!reflections_) throw std::logic_error("SsrPass::result needs setSource first");
        return *reflections_;
    }

    void SsrPass::record(Rhi::CommandList& commandList, const View& view)
    {
        if (!reflections_) throw std::logic_error("SsrPass::record needs setSource first");
        const Push push{view.projectionX, view.projectionY, view.distance, view.intensity};
        commandList.beginRegion("Reflections");
        commandList.beginRendering(*reflections_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *group_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();
        commandList.endRegion();
    }

} // Lens::Internal
