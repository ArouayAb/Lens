#include "engine/post/ToneMapPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    ToneMapPass::ToneMapPass(Rhi::Device& device, const Rhi::RenderTarget& target) : device_(device)
    {
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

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

    void ToneMapPass::dropGroups()
    {
        for (auto& plane : groups_) for (auto& row : plane) for (auto& group : row) group.reset();
    }

    void ToneMapPass::setBlurred(const Rhi::RenderTexture& blurred)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::setBlurred needs setSource first");
        blurred_ = &blurred;
        dropGroups();
    }

    void ToneMapPass::setSource(const Rhi::RenderTexture& scene)
    {
        scene_ = &scene;
        dropGroups(); // made for the old scene image
    }

    void ToneMapPass::setBloom(const Rhi::RenderTexture& bloom)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::setBloom needs setSource first");
        bloom_ = &bloom;
        dropGroups();
    }

    void ToneMapPass::setReflections(const Rhi::RenderTexture& reflections)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::setReflections needs setSource first");
        reflections_ = &reflections;
        dropGroups();
    }

    std::unique_ptr<Rhi::BindGroup>& ToneMapPass::groupFor(bool blurred, bool withBloom, bool reflections)
    {
        std::unique_ptr<Rhi::BindGroup>& group = groups_[blurred ? 1 : 0][withBloom ? 1 : 0][reflections ? 1 : 0];
        if (!group) {
            const Rhi::BindGroupEntry entries[] = {{0, nullptr, blurred ? blurred_ : scene_}, {1, nullptr, withBloom ? bloom_ : scene_}, {2, nullptr, reflections ? reflections_ : scene_}};
            group = device_.createBindGroup(*layout_, entries);
        }
        return group;
    }

    const Rhi::BindGroup& ToneMapPass::sceneBindings(bool blurred)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::sceneBindings needs setSource first");
        if (blurred && blurred_ == nullptr) throw std::logic_error("ToneMapPass::sceneBindings with the depth of field needs setBlurred first");
        return *groupFor(blurred, false, false);
    }

    void ToneMapPass::draw(Rhi::CommandList& commandList, float exposureStops, ToneMapper mapper, float bloom, bool reflections, bool blurred, const ColorGrade& grade)
    {
        if (scene_ == nullptr) throw std::logic_error("ToneMapPass::draw needs setSource first");
        const bool withBloom = bloom > 0.0f;
        if (withBloom && bloom_ == nullptr) throw std::logic_error("ToneMapPass::draw with bloom needs setBloom first");
        if (reflections && reflections_ == nullptr) throw std::logic_error("ToneMapPass::draw with reflections needs setReflections first");
        if (blurred && blurred_ == nullptr) throw std::logic_error("ToneMapPass::draw with the depth of field needs setBlurred first");
        const Rhi::BindGroup& group = *groupFor(blurred, withBloom, reflections);
        const Push push{exposureFactor(exposureStops), static_cast<uint32_t>(mapper), withBloom ? bloom : 0.0f, reflections ? 1.0f : 0.0f,
                         {grade.contrast, grade.saturation, grade.warmth, grade.vignette}, {grade.vignetteRadius, 0.0f, 0.0f, 0.0f}};
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, group);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
    }

} // Lens::Internal
