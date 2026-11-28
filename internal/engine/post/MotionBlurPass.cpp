#include "engine/post/MotionBlurPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    MotionBlurPass::MotionBlurPass(Rhi::Device& device) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        Rhi::PipelineDesc desc;
        desc.shader = "motionblur";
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

    void MotionBlurPass::setSource(const Rhi::RenderTexture& source, const Rhi::RenderTexture& depthNormals)
    {
        device_.waitIdle(); // frames in flight still read the old image and group
        Rhi::RenderTextureDesc desc;
        desc.extent = source.extent();
        desc.colorFormat = Rhi::Format::Rgba16Float;
        blurred_ = device_.createRenderTexture(desc);
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, &source}, {1, nullptr, &depthNormals}, {2, nullptr, &depthNormals, 1}}; // the velocity is the depth image's second image
        group_ = device_.createBindGroup(*layout_, entries);
        bytes_ = static_cast<uint64_t>(desc.extent.width) * desc.extent.height * 8;
    }

    const Rhi::RenderTexture& MotionBlurPass::result() const
    {
        if (!blurred_) throw std::logic_error("MotionBlurPass::result needs setSource first");
        return *blurred_;
    }

    void MotionBlurPass::record(Rhi::CommandList& commandList, const View& view)
    {
        if (!blurred_) throw std::logic_error("MotionBlurPass::record needs setSource first");
        const Push push{view.reproject, view.projX, view.projY, view.strength, view.maxPixels};
        commandList.beginRegion("Motion blur");
        commandList.beginRendering(*blurred_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *group_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();
        commandList.endRegion();
    }

} // Lens::Internal
