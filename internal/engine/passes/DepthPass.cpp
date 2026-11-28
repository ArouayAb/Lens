#include "engine/passes/DepthPass.hpp"

#include <stdexcept>
#include "engine/frame/FrameUniforms.hpp"
#include "engine/frame/InstanceBuffers.hpp"
#include "engine/geometry/Mesh.hpp"

namespace Lens::Internal {

    namespace {

        constexpr uint64_t bytesPlain = 8 + 4;               // 16-bit floats in four channels, and a depth buffer
        constexpr uint64_t bytesWithVelocity = bytesPlain + 4; // and the velocity: two of them

    } // namespace

    DepthPass::DepthPass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout) : device_(device)
    {
        Rhi::PipelineDesc desc;
        desc.shader = "aonormal";
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.depthTest = true;
        desc.depthWrite = true;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.stride = sizeof(Vertex);
        desc.vertexLayout.attributes = {{0, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position))},
                                        {1, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, normal))}};
        desc.instanceLayout = sceneInstanceLayout();
        desc.bindGroupLayouts = {&frameLayout};
        desc.pushConstantSize = sizeof(float); // the reflectivity of the material of each draw
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;
        desc.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        plainPipeline_ = device.createPipeline(desc);
        desc.shader = "aovelocity";
        desc.extraColorFormats = {Rhi::Format::Rg16Float}; // the velocity
        desc.instanceLayout = motionInstanceLayout();
        velocityPipeline_ = device.createPipeline(desc);
    }

    bool DepthPass::adapt(Rhi::Extent extent, bool velocity)
    {
        if (image_ && image_->extent() == extent && velocity_ == velocity) return false;
        device_.waitIdle(); // frames in flight still read the old images
        Rhi::RenderTextureDesc desc;
        desc.extent = extent;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        if (velocity) desc.extraColorFormats = {Rhi::Format::Rg16Float}; // written by the same pass
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f}; // a depth that is averaged with another is no depth
        image_ = device_.createRenderTexture(desc);
        velocity_ = velocity;
        bytes_ = static_cast<uint64_t>(extent.width) * extent.height * (velocity ? bytesWithVelocity : bytesPlain);
        return true;
    }

    const Rhi::RenderTexture& DepthPass::image() const
    {
        if (!image_) throw std::logic_error("DepthPass::image needs adapt first");
        return *image_;
    }

    PassCount DepthPass::record(Rhi::CommandList& commandList, ScenePass& scene, const Rhi::BindGroup& frameGroup)
    {
        if (!image_) throw std::logic_error("DepthPass::record needs adapt first");
        if (!scene.isPrepared()) throw std::logic_error("DepthPass::record needs the scene pass prepared for the frame first"); // before any pass is begun
        if (velocity_ && !scene.hasMotion()) throw std::logic_error("DepthPass::record with the velocity needs the scene pass prepared with the motion on first");
        commandList.beginRegion("Depth");
        // Nothing drawn is a distance of 0 and a velocity of 0, which the next steps read as open sky.
        commandList.beginRendering(*image_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f});
        const PassCount drawn = scene.recordDepthNormals(commandList, velocity_ ? *velocityPipeline_ : *plainPipeline_, frameGroup, velocity_);
        commandList.endRendering();
        commandList.endRegion();
        return drawn;
    }

} // Lens::Internal
