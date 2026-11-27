#include "engine/ToneMapPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    ToneMapPass::ToneMapPass(Rhi::Device& device, const Rhi::RenderTarget& target) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

        Rhi::PipelineDesc pipeline;
        pipeline.shader = "tonemap";
        pipeline.colorFormat = target.colorFormat();
        pipeline.depthFormat = target.depthFormat(); // the pass has a depth image; this does not use it
        pipeline.depthTest = false;
        pipeline.depthWrite = false;
        pipeline.cull = Rhi::CullMode::None;
        pipeline.vertexLayout.none = true; // the vertex shader makes the triangle from the vertex number
        pipeline.bindGroupLayouts = {layout_.get()};
        pipeline.pushConstantSize = sizeof(Push);
        pipeline.pushConstantStages = Rhi::ShaderStage::Fragment;
        pipeline_ = device.createPipeline(pipeline);
    }

    void ToneMapPass::setSource(const Rhi::RenderTexture& scene)
    {
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, &scene}, {1, nullptr, &scene}};
        group_ = device_.createBindGroup(*layout_, entries);
        scene_ = &scene;
        bloomGroup_.reset(); // made for the old scene image
    }

    void ToneMapPass::setBloom(const Rhi::RenderTexture& bloom)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::setBloom needs setSource first");
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, scene_}, {1, nullptr, &bloom}};
        bloomGroup_ = device_.createBindGroup(*layout_, entries);
    }

    void ToneMapPass::draw(Rhi::CommandList& commandList, float exposureStops, ToneMapper mapper, float bloom)
    {
        if (!group_) throw std::logic_error("ToneMapPass::draw needs setSource first");
        if (bloom > 0.0f && !bloomGroup_) throw std::logic_error("ToneMapPass::draw with bloom needs setBloom first");
        const bool withBloom = bloom > 0.0f;
        const Push push{exposureFactor(exposureStops), static_cast<uint32_t>(mapper), withBloom ? bloom : 0.0f};
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, withBloom ? *bloomGroup_ : *group_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
    }

} // Lens::Internal
