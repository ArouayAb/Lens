#include "engine/ShadowPass.hpp"

namespace Lens::Internal {

    ShadowPass::ShadowPass(Rhi::Device& device) : device_(device)
    {
        // The pass draws meshes with only their positions, seen from the sun, and nothing else: no bind groups, no colour.
        Rhi::PipelineDesc desc;
        desc.shader = "shadow";
        desc.colorFormat = Rhi::Format::Undefined;
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.depthTest = true;
        desc.depthWrite = true;
        desc.cull = Rhi::CullMode::None; // thin and one-sided things cast shadows too
        desc.vertexLayout.stride = sizeof(Vertex);
        desc.vertexLayout.attributes = {{0, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position))}};
        desc.pushConstantSize = sizeof(Push);
        desc.pushConstantStages = Rhi::ShaderStage::Vertex;
        pipeline_ = device.createPipeline(desc);

        createMap(shadowMapResolution(ShadowQuality::Off)); // no shadows yet: a map of one pixel, so that there is something to bind
    }

    void ShadowPass::createMap(uint32_t resolution)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {resolution, resolution};
        desc.colorFormat = Rhi::Format::Undefined; // only depth
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        // (The shader reads the stored depth with this sampler and compares it itself: the hardware's comparing samplers are not available on every
        // platform, MoltenVK for one.)
        map_ = device_.createRenderTexture(desc);
        needsClear_ = true;
    }

    bool ShadowPass::adapt(ShadowQuality quality)
    {
        const uint32_t wanted = shadowMapResolution(quality);
        if (map_->extent().width == wanted) return false;
        device_.waitIdle(); // frames in flight still read the old map through their groups
        createMap(wanted);
        return true;
    }

    void ShadowPass::prepare(ShadowQuality quality, const SceneImpl& scene, const AssetsImpl& assets, const FrameLights& lights)
    {
        casters_.clear();
        shadow_.reset();
        seen_ = 0;
        if (quality == ShadowQuality::Off) return;

        Bounds bounds; // the box around the casters, which the sun's view is fitted to
        for (const auto [entity, renderer] : scene.registry().view<const MeshRenderer>().each()) {
            const Mesh* mesh = assets.tryMesh(renderer.mesh); // null for a mesh that was released: that entity is not drawn
            if (mesh == nullptr) continue;
            ++seen_;
            if (assets.materialOrDefault(renderer.material).alphaMode() == AlphaMode::Blend) continue;
            const Mat4 model = scene.worldMatrixOf(entity);
            bounds.include(transformBounds(mesh->boundsMin(), mesh->boundsMax(), model));
            casters_.push_back({model, mesh});
        }
        const bool sunShines = lights.lightColor.x + lights.lightColor.y + lights.lightColor.z > 0.0f;
        if (sunShines && !bounds.empty()) {
            shadow_ = fitDirectionalShadow(bounds, {lights.lightDirection.x, lights.lightDirection.y, lights.lightDirection.z}, map_->extent().width);
        }
    }

    PassCount ShadowPass::record(Rhi::CommandList& commandList, ShadowQuality quality)
    {
        PassCount drawn;
        if (quality == ShadowQuality::Off && !needsClear_) return drawn;
        commandList.beginRegion("Shadows");
        commandList.beginRendering(*map_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        if (shadow_) {
            commandList.setPipeline(*pipeline_);
            for (const Caster& caster : casters_) {
                const Push push{shadow_->viewProjection * caster.model};
                commandList.pushConstants(&push, sizeof(push));
                caster.mesh->draw(commandList);
                ++drawn.drawCalls;
                ++drawn.entitiesDrawn;
                drawn.triangles += caster.mesh->indexCount() / 3;
            }
            drawn.entitiesSeen = seen_;
        }
        commandList.endRendering();
        commandList.endRegion();
        needsClear_ = false;
        return drawn;
    }

} // Lens::Internal
