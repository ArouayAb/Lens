#include "engine/AoPass.hpp"

#include <stdexcept>
#include "engine/FrameUniforms.hpp"
#include "engine/InstanceBuffers.hpp"
#include "engine/Mesh.hpp"

namespace Lens::Internal {

    namespace {

        // What a pixel of each image costs, in bytes.
        constexpr uint64_t bytesNormals = 8 + 4;    // 16-bit floats in four channels, and a depth buffer
        constexpr uint64_t bytesOcclusion = 4;

    } // namespace

    AoPass::AoPass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout) : device_(device)
    {
        oneLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        twoLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

        Rhi::PipelineDesc normals;
        normals.shader = "aonormal";
        normals.colorFormat = Rhi::Format::Rgba16Float;
        normals.depthFormat = Rhi::Format::Depth32Float;
        normals.depthTest = true;
        normals.depthWrite = true;
        normals.cull = Rhi::CullMode::None;
        normals.vertexLayout.stride = sizeof(Vertex);
        normals.vertexLayout.attributes = {{0, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position))},
                                           {1, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, normal))}};
        normals.instanceLayout = matrixInstanceLayout();
        normals.bindGroupLayouts = {&frameLayout};
        normals.pushConstantSize = sizeof(float); // the reflectivity of the material of each draw
        normals.pushConstantStages = Rhi::ShaderStage::Fragment;
        normals.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        normalsPipeline_ = device.createPipeline(normals);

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

    bool AoPass::adapt(Rhi::Extent extent)
    {
        if (normals_ && normals_->extent() == extent) return false;
        device_.waitIdle(); // frames in flight still read the old images
        Rhi::RenderTextureDesc desc;
        desc.extent = extent;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f}; // a depth that is averaged with another is no depth
        normals_ = device_.createRenderTexture(desc);
        desc.colorFormat = Rhi::Format::Rgba8Unorm;
        desc.depthFormat = Rhi::Format::Undefined;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        raw_ = device_.createRenderTexture(desc);
        desc.sampler = {Rhi::FilterMode::Linear, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        blurred_ = device_.createRenderTexture(desc);

        const Rhi::BindGroupEntry normalsEntry{0, nullptr, normals_.get()};
        occlusionGroup_ = device_.createBindGroup(*oneLayout_, {&normalsEntry, 1});
        const Rhi::BindGroupEntry blurEntries[] = {{0, nullptr, raw_.get()}, {1, nullptr, normals_.get()}};
        blurGroup_ = device_.createBindGroup(*twoLayout_, blurEntries);
        const uint64_t pixels = static_cast<uint64_t>(extent.width) * extent.height;
        bytes_ = pixels * (bytesNormals + 2 * bytesOcclusion);
        return true;
    }

    const Rhi::RenderTexture& AoPass::result() const
    {
        if (!blurred_) throw std::logic_error("AoPass::result needs adapt first");
        return *blurred_;
    }

    const Rhi::RenderTexture& AoPass::depthNormals() const
    {
        if (!normals_) throw std::logic_error("AoPass::depthNormals needs adapt first");
        return *normals_;
    }

    PassCount AoPass::record(Rhi::CommandList& commandList, ScenePass& scene, const Rhi::BindGroup& frameGroup, const View& view, bool occlusion)
    {
        if (!normals_) throw std::logic_error("AoPass::record needs adapt first");
        if (!scene.isPrepared()) throw std::logic_error("AoPass::record needs the scene pass prepared for the frame first"); // before any pass is begun
        commandList.beginRegion("Ambient occlusion");

        // Nothing drawn is a depth of 0, which the next steps read as open sky.
        commandList.beginRendering(*normals_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
        const PassCount drawn = scene.recordDepthNormals(commandList, *normalsPipeline_, frameGroup);
        commandList.endRendering();

        if (!occlusion) {
            commandList.endRegion();
            return drawn;
        }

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
        return drawn;
    }

} // Lens::Internal
