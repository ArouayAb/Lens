#include "engine/passes/ParticlePass.hpp"

#include <stdexcept>
#include "engine/frame/FrameUniforms.hpp"

namespace Lens::Internal {

    Rhi::InstanceLayout particleInstanceLayout()
    {
        Rhi::InstanceLayout layout;
        layout.stride = sizeof(ParticleInstance);
        layout.attributes = {{0, Rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(ParticleInstance, positionSize))},
                             {1, Rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(ParticleInstance, color))}};
        return layout;
    }

    ParticlePass::ParticlePass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout, uint32_t framesInFlight)
        : device_(device), frameLayout_(frameLayout), instances_(device, framesInFlight, sizeof(ParticleInstance))
    {
    }

    std::unique_ptr<Rhi::Pipeline> ParticlePass::makePipeline(const Rhi::RenderTexture& image, Rhi::BlendMode blend) const
    {
        Rhi::PipelineDesc desc;
        desc.shader = "particle";
        desc.colorFormat = image.colorFormat();
        desc.depthFormat = image.depthFormat();
        desc.depthTest = true;   // behind a wall is hidden
        desc.depthWrite = false; // and a particle does not hide the ones behind it: they add or blend
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true; // the vertex shader makes the square from the vertex number
        desc.instanceLayout = particleInstanceLayout();
        desc.blend = blend;
        desc.samples = image.samples();
        desc.bindGroupLayouts = {&frameLayout_};
        desc.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        return device_.createPipeline(desc);
    }

    void ParticlePass::adapt(const Rhi::RenderTexture& image)
    {
        if (additive_ && image.colorFormat() == colorFormat_ && image.depthFormat() == depthFormat_ && image.samples() == samples_) return;
        device_.waitIdle(); // frames in flight still use the old pipelines
        additive_ = makePipeline(image, Rhi::BlendMode::Additive);
        alpha_ = makePipeline(image, Rhi::BlendMode::Alpha);
        colorFormat_ = image.colorFormat();
        depthFormat_ = image.depthFormat();
        samples_ = image.samples();
    }

    std::unique_ptr<Rhi::Pipeline> ParticlePass::makeOverPipeline(Rhi::Format colorFormat, Rhi::BlendMode blend) const
    {
        Rhi::PipelineDesc desc;
        desc.shader = "particleover";
        desc.colorFormat = colorFormat;
        desc.depthTest = false; // the shader tests against the depth image
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true;
        desc.instanceLayout = particleInstanceLayout();
        desc.blend = blend;
        desc.bindGroupLayouts = {&frameLayout_, depthLayout_.get()};
        desc.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        return device_.createPipeline(desc);
    }

    void ParticlePass::adaptOver(Rhi::Format colorFormat)
    {
        if (overAdditive_ && colorFormat == overFormat_) return;
        device_.waitIdle(); // frames in flight still use the old pipelines
        if (!depthLayout_) depthLayout_ = device_.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        overAdditive_ = makeOverPipeline(colorFormat, Rhi::BlendMode::Additive);
        overAlpha_ = makeOverPipeline(colorFormat, Rhi::BlendMode::Alpha);
        overFormat_ = colorFormat;
    }

    void ParticlePass::bindDepth(const Rhi::RenderTexture& depthNormals)
    {
        if (!depthLayout_) depthLayout_ = device_.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        device_.waitIdle(); // frames in flight still read the old group
        const Rhi::BindGroupEntry entry{0, nullptr, &depthNormals};
        depthGroup_ = device_.createBindGroup(*depthLayout_, {&entry, 1});
    }

    PassCount ParticlePass::drawBatches(Rhi::CommandList& commandList, const ParticleDraw& draw, const Rhi::Pipeline& additive, const Rhi::Pipeline& alpha, const Rhi::BindGroup& frameGroup,
                                        const Rhi::BindGroup* depthGroup)
    {
        PassCount drawn;
        const Rhi::Pipeline* bound = nullptr;
        for (const ParticleSystem::Batch& batch : draw.batches) {
            const Rhi::Pipeline* pipeline = batch.blend == ParticleBlend::Alpha ? &alpha : &additive;
            if (pipeline != bound) {
                commandList.setPipeline(*pipeline);
                commandList.setBindGroup(0, frameGroup); // binding groups is tied to the pipeline layout: the same, but set again with a new pipeline, as the scene pass does
                if (depthGroup != nullptr) commandList.setBindGroup(1, *depthGroup);
                bound = pipeline;
            }
            commandList.drawInstanced(6, batch.count, batch.first);
            ++drawn.drawCalls;
            drawn.entitiesDrawn += batch.count;
            drawn.triangles += 2ull * batch.count;
        }
        drawn.entitiesSeen = drawn.entitiesDrawn;
        return drawn;
    }

    PassCount ParticlePass::record(Rhi::CommandList& commandList, uint32_t frame, const Rhi::BindGroup& frameGroup, const ParticleDraw& draw)
    {
        if (draw.batches.empty() || draw.instances.empty() || !additive_) return {};
        commandList.setInstanceBuffer(instances_.upload(frame, draw.instances.data(), draw.instances.size()));
        return drawBatches(commandList, draw, *additive_, *alpha_, frameGroup, nullptr);
    }

    PassCount ParticlePass::recordOver(Rhi::CommandList& commandList, uint32_t frame, const Rhi::BindGroup& frameGroup, const ParticleDraw& draw)
    {
        if (!overAdditive_ || !depthGroup_) throw std::logic_error("ParticlePass::recordOver needs adaptOver and bindDepth first");
        if (draw.batches.empty() || draw.instances.empty()) return {};
        commandList.setInstanceBuffer(instances_.upload(frame, draw.instances.data(), draw.instances.size()));
        return drawBatches(commandList, draw, *overAdditive_, *overAlpha_, frameGroup, depthGroup_.get());
    }

} // Lens::Internal
