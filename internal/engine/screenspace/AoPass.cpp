#include "engine/screenspace/AoPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    namespace {

        constexpr uint64_t bytesOcclusion = 4; // what a pixel of each of the two images costs

    } // namespace

    AoPass::AoPass(Rhi::Device& device) : device_(device)
    {
        oneLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        twoLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

        Rhi::PipelineDesc screen;
        screen.colorFormat = Rhi::Format::Rgba8Unorm;
        screen.depthTest = false;
        screen.depthWrite = false;
        screen.cull = Rhi::CullMode::None;
        screen.vertexLayout.none = true;
        screen.pushConstantStages = Rhi::ShaderStage::Fragment;
        screen.shader = "ao";
        screen.bindGroupLayouts = {oneLayout_.get()};
        screen.pushConstantSize = sizeof(Push);
        occlusionPipeline_ = device.createPipeline(screen);
        screen.shader = "aoblur";
        screen.bindGroupLayouts = {twoLayout_.get()};
        screen.pushConstantSize = 0;
        screen.pushConstantStages = Rhi::ShaderStage::Vertex;
        blurPipeline_ = device.createPipeline(screen);
    }

    bool AoPass::adapt(const Rhi::RenderTexture& depthNormals)
    {
        if (blurred_ && depth_ == &depthNormals && blurred_->extent() == depthNormals.extent()) return false;
        device_.waitIdle(); // frames in flight still read the old images
        Rhi::RenderTextureDesc desc;
        desc.extent = depthNormals.extent();
        desc.colorFormat = Rhi::Format::Rgba8Unorm;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        raw_ = device_.createRenderTexture(desc);
        desc.sampler = {Rhi::FilterMode::Linear, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        blurred_ = device_.createRenderTexture(desc);

        const Rhi::BindGroupEntry depthEntry{0, nullptr, &depthNormals};
        occlusionGroup_ = device_.createBindGroup(*oneLayout_, {&depthEntry, 1});
        const Rhi::BindGroupEntry blurEntries[] = {{0, nullptr, raw_.get()}, {1, nullptr, &depthNormals}};
        blurGroup_ = device_.createBindGroup(*twoLayout_, blurEntries);
        depth_ = &depthNormals;
        bytes_ = static_cast<uint64_t>(desc.extent.width) * desc.extent.height * 2 * bytesOcclusion;
        return true;
    }

    const Rhi::RenderTexture& AoPass::result() const
    {
        if (!blurred_) throw std::logic_error("AoPass::result needs adapt first");
        return *blurred_;
    }

    void AoPass::record(Rhi::CommandList& commandList, const View& view)
    {
        if (!blurred_) throw std::logic_error("AoPass::record needs adapt first");
        commandList.beginRegion("Ambient occlusion");
        const Push push{view.projectionX, view.projectionY, view.radius, view.intensity};
        commandList.beginRendering(*raw_, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*occlusionPipeline_);
        commandList.setBindGroup(0, *occlusionGroup_);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();

        commandList.beginRendering(*blurred_, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
        commandList.setPipeline(*blurPipeline_);
        commandList.setBindGroup(0, *blurGroup_);
        commandList.draw(3);
        commandList.endRendering();
        commandList.endRegion();
    }

} // Lens::Internal
