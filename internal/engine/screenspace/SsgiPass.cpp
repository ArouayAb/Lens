#include "engine/screenspace/SsgiPass.hpp"

#include <algorithm>
#include <stdexcept>

namespace Lens::Internal {

    namespace {

        Rhi::BindGroupLayoutDesc textures(uint32_t count)
        {
            Rhi::BindGroupLayoutDesc desc;
            for (uint32_t i = 0; i < count; ++i) desc.bindings.push_back({i, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment});
            return desc;
        }

    } // namespace

    SsgiPass::SsgiPass(Rhi::Device& device) : device_(device)
    {
        traceLayout_ = device.createBindGroupLayout(textures(3));
        temporalLayout_ = device.createBindGroupLayout(textures(4));
        blurLayout_ = device.createBindGroupLayout(textures(2));
        Rhi::PipelineDesc desc;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true;
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;
        desc.shader = "ssgitrace";
        desc.bindGroupLayouts = {traceLayout_.get()};
        desc.pushConstantSize = sizeof(TracePush);
        tracePipeline_ = device.createPipeline(desc);
        desc.shader = "ssgitemporal";
        desc.bindGroupLayouts = {temporalLayout_.get()};
        desc.pushConstantSize = sizeof(TemporalPush);
        temporalPipeline_ = device.createPipeline(desc);
        desc.shader = "ssgiblur";
        desc.bindGroupLayouts = {blurLayout_.get()};
        desc.pushConstantSize = 0;
        desc.pushConstantStages = Rhi::ShaderStage::Vertex;
        blurPipeline_ = device.createPipeline(desc);
    }

    bool SsgiPass::adapt(Rhi::Extent extent)
    {
        const Rhi::Extent half{std::max(1u, extent.width / 2), std::max(1u, extent.height / 2)};
        if (result_ && result_->extent() == half) return false;
        device_.waitIdle(); // frames in flight still read the old images
        Rhi::RenderTextureDesc desc;
        desc.extent = half;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        raw_ = device_.createRenderTexture(desc);
        accum_ = device_.createRenderTexture(desc);
        result_ = device_.createRenderTexture(desc);
        bytes_ = 3ull * half.width * half.height * 8;
        resultDrawn_ = false;
        hasHistory_ = false;
        traceGroup_.reset(); // made for the old images
        temporalGroup_.reset();
        blurGroup_.reset();
        return true;
    }

    void SsgiPass::setSource(const Rhi::RenderTexture& radiance, const Rhi::RenderTexture& depthNormals)
    {
        if (!result_) throw std::logic_error("SsgiPass::setSource needs adapt first");
        device_.waitIdle(); // frames in flight still read the old groups
        const Rhi::BindGroupEntry trace[] = {{0, nullptr, &radiance}, {1, nullptr, &depthNormals}, {2, nullptr, &depthNormals, 1}};
        traceGroup_ = device_.createBindGroup(*traceLayout_, trace);
        const Rhi::BindGroupEntry temporal[] = {{0, nullptr, raw_.get()}, {1, nullptr, result_.get()}, {2, nullptr, &depthNormals}, {3, nullptr, &depthNormals, 1}};
        temporalGroup_ = device_.createBindGroup(*temporalLayout_, temporal);
        const Rhi::BindGroupEntry blur[] = {{0, nullptr, accum_.get()}, {1, nullptr, &depthNormals}};
        blurGroup_ = device_.createBindGroup(*blurLayout_, blur);
    }

    const Rhi::RenderTexture& SsgiPass::result() const
    {
        if (!result_) throw std::logic_error("SsgiPass::result needs adapt first");
        return *result_;
    }

    void SsgiPass::record(Rhi::CommandList& commandList, const View& view)
    {
        if (!result_ || !traceGroup_) throw std::logic_error("SsgiPass::record needs adapt and setSource first");
        commandList.beginRegion("Global illumination");
        // The result is read as the history, and by the scene: it has to have been drawn into once, whatever else happens.
        if (!resultDrawn_ || !view.radianceReady) {
            commandList.beginRendering(*result_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
            commandList.endRendering();
            resultDrawn_ = true;
            hasHistory_ = false;
        }
        if (!view.radianceReady) { // nothing to take light from yet: black
            commandList.endRegion();
            return;
        }
        const TracePush trace{view.projX, view.projY, view.radius, view.intensity, static_cast<float>(view.frame % 4096), {0.0f, 0.0f, 0.0f}};
        commandList.beginRendering(*raw_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
        commandList.setPipeline(*tracePipeline_);
        commandList.setBindGroup(0, *traceGroup_);
        commandList.pushConstants(&trace, sizeof(trace));
        commandList.draw(3);
        commandList.endRendering();

        const TemporalPush temporal{view.reproject, view.projX, view.projY, hasHistory_ ? view.history : 0.0f, 0.0f};
        commandList.beginRendering(*accum_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
        commandList.setPipeline(*temporalPipeline_);
        commandList.setBindGroup(0, *temporalGroup_);
        commandList.pushConstants(&temporal, sizeof(temporal));
        commandList.draw(3);
        commandList.endRendering();

        commandList.beginRendering(*result_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
        commandList.setPipeline(*blurPipeline_);
        commandList.setBindGroup(0, *blurGroup_);
        commandList.draw(3);
        commandList.endRendering();
        hasHistory_ = true;
        commandList.endRegion();
    }

} // Lens::Internal
