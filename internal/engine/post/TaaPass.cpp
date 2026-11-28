#include "engine/post/TaaPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    TaaPass::TaaPass(Rhi::Device& device) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                 {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                 {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                 {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        copyLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        Rhi::PipelineDesc desc;
        desc.shader = "taa";
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true;
        desc.bindGroupLayouts = {layout_.get()};
        desc.pushConstantSize = sizeof(Push);
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;
        pipeline_ = device.createPipeline(desc);
        Rhi::PipelineDesc copy;
        copy.shader = "taacopy";
        copy.colorFormat = Rhi::Format::Rgba16Float;
        copy.depthTest = false;
        copy.depthWrite = false;
        copy.cull = Rhi::CullMode::None;
        copy.vertexLayout.none = true;
        copy.bindGroupLayouts = {copyLayout_.get()};
        copyPipeline_ = device.createPipeline(copy);
    }

    void TaaPass::setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals)
    {
        device_.waitIdle(); // frames in flight still read the old images and groups
        Rhi::RenderTextureDesc desc;
        desc.extent = scene.extent();
        desc.colorFormat = Rhi::Format::Rgba16Float;
        result_ = device_.createRenderTexture(desc);
        history_ = device_.createRenderTexture(desc);
        const Rhi::BindGroupEntry entries[] = {{0, nullptr, &scene}, {1, nullptr, &depthNormals}, {2, nullptr, history_.get()}, {3, nullptr, &depthNormals, 1}}; // the velocity is the depth image's second image
        group_ = device_.createBindGroup(*layout_, entries);
        const Rhi::BindGroupEntry copyEntries[] = {{0, nullptr, result_.get()}};
        copyGroup_ = device_.createBindGroup(*copyLayout_, copyEntries);
        bytes_ = 2ull * desc.extent.width * desc.extent.height * 8;
        hasHistory_ = false;
    }

    const Rhi::RenderTexture& TaaPass::result() const
    {
        if (!result_) throw std::logic_error("TaaPass::result needs setSource first");
        return *result_;
    }

    void TaaPass::beginOver(Rhi::CommandList& commandList)
    {
        if (!result_ || !hasHistory_) throw std::logic_error("TaaPass::beginOver needs record first");
        Rhi::RenderingDesc over;
        over.keepColor = true;
        commandList.beginRendering(*result_, over);
    }

    void TaaPass::endOver(Rhi::CommandList& commandList)
    {
        commandList.endRendering();
    }

    void TaaPass::record(Rhi::CommandList& commandList, const View& view)
    {
        if (!result_) throw std::logic_error("TaaPass::record needs setSource first");
        if (!hasHistory_) { // the history has never been drawn: it is cleared, so there is nothing to read that is not there
            commandList.beginRendering(*history_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
            commandList.endRendering();
        }
        const Push push{view.reproject, view.projX, view.projY, hasHistory_ ? view.history : 0.0f, 0.0f};
        commandList.beginRegion("Temporal anti-aliasing");
        commandList.beginRendering(*result_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *group_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();
        commandList.beginRendering(*history_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*copyPipeline_);
        commandList.setBindGroup(0, *copyGroup_);
        commandList.draw(3);
        commandList.endRendering();
        commandList.endRegion();
        hasHistory_ = true;
    }

} // Lens::Internal
