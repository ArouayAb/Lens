#include "engine/passes/ShadowPass.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Lens::Internal {

    namespace {

        // How far, in pixels of the shadow map, the shader's lookup of a point can reach around it: the filter takes the pixels 1 away, and this is twice that, to be safe about rounding.
        constexpr float shadowFilterReach = 3.0f;

        // How much of a slice, at its far end, is blended into the next one (or into light, for the last).
        constexpr float blendFraction = 0.1f;

    } // namespace

    ShadowPass::ShadowPass(Rhi::Device& device, uint32_t framesInFlight) : device_(device), instanceBuffers_(device, framesInFlight)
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
        desc.instanceLayout = matrixInstanceLayout(); // the sun's matrix times the caster's, for each instance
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

    void ShadowPass::prepare(ShadowQuality quality, const ShadowView& view, const SceneImpl& scene, const AssetsImpl& assets, const FrameLights& lights)
    {
        casters_.clear();
        for (std::vector<uint32_t>& list : cascadeCasters_) list.clear();
        shadows_.reset();
        seen_ = 0;
        if (quality == ShadowQuality::Off) return;

        for (const auto [entity, renderer] : scene.registry().view<const MeshRenderer>().each()) {
            const Mesh* mesh = assets.tryMesh(renderer.mesh); // null for a mesh that was released: that entity is not drawn
            if (mesh == nullptr) continue;
            ++seen_;
            if (assets.materialOrDefault(renderer.material).alphaMode() == AlphaMode::Blend) continue;
            const Mat4 model = scene.worldMatrixOf(entity);
            casters_.push_back({model, mesh, transformBounds(mesh->boundsMin(), mesh->boundsMax(), model), lodLevelFor(*mesh, model, view.lod)});
        }
        const bool sunShines = lights.lightColor.x + lights.lightColor.y + lights.lightColor.z > 0.0f;
        const Vec3 direction{lights.lightDirection.x, lights.lightDirection.y, lights.lightDirection.z};
        const float nearPlane = view.camera.nearPlane;
        const float farthest = std::min(view.distance, view.camera.farPlane);
        if (!sunShines || casters_.empty() || length(direction) < 1e-6f || !(farthest > nearPlane)) return;

        const uint32_t count = std::clamp<uint32_t>(view.cascades, 1, maxShadowCascades);
        const std::array<float, maxShadowCascades> splits = cascadeSplits(nearPlane, farthest, count);
        const uint32_t tile = count > 1 ? map_->extent().width / 2 : map_->extent().width;
        const LightAxes axes = lightAxes(direction);

        ShadowSet set;
        set.count = count;
        set.distance = farthest;
        float sliceNear = nearPlane;
        for (uint32_t i = 0; i < count; ++i) {
            const SliceSphere sphere = sliceSphere(view.camera, sliceNear, splits[i]);

            // The casters that can shadow this slice: on the plane across the light, those whose box overlaps the slice's sphere, widened by what the shader's lookup can reach (the 3 by 3
            // filter, and the offset along the normal).
            const float texel = 2.0f * sphere.radius / static_cast<float>(tile);
            const float reach = sphere.radius + (1.5f + shadowFilterReach) * texel;
            const float centerU = dot(sphere.center, axes.right);
            const float centerV = dot(sphere.center, axes.up);
            Bounds used;
            for (uint32_t c = 0; c < casters_.size(); ++c) {
                const Bounds& box = casters_[c].bounds;
                if (view.cull) {
                    const Vec3 middle = (box.min + box.max) * 0.5f;
                    const Vec3 half = (box.max - box.min) * 0.5f;
                    const float boxU = dot(middle, axes.right);
                    const float boxV = dot(middle, axes.up);
                    const float halfU = std::fabs(axes.right.x) * half.x + std::fabs(axes.right.y) * half.y + std::fabs(axes.right.z) * half.z;
                    const float halfV = std::fabs(axes.up.x) * half.x + std::fabs(axes.up.y) * half.y + std::fabs(axes.up.z) * half.z;
                    // Written so that a number that is not a number keeps the caster.
                    if (boxU + halfU < centerU - reach || boxU - halfU > centerU + reach || boxV + halfV < centerV - reach || boxV - halfV > centerV + reach) continue;
                }
                cascadeCasters_[i].push_back(c);
                used.include(box);
            }

            ShadowCascade cascade = fitCascade(sphere, used, direction, tile);
            cascade.splitFar = splits[i];
            cascade.blendStart = splits[i] - blendFraction * (splits[i] - sliceNear); // the next slice starts here, so that it holds what is blended
            cascade.uvScale = count > 1 ? 0.5f : 1.0f;
            cascade.uvTexel = 1.0f / static_cast<float>(map_->extent().width);
            cascade.uvOffsetX = count > 1 ? static_cast<float>(i % 2) * 0.5f : 0.0f;
            cascade.uvOffsetY = count > 1 ? static_cast<float>(i / 2) * 0.5f : 0.0f;
            set.cascades[i] = cascade;

            sliceNear = std::max(nearPlane, cascade.blendStart); // a little before this one ends, so that the shader can blend from one to the other where they meet
        }
        shadows_ = set;
    }

    PassCount ShadowPass::record(Rhi::CommandList& commandList, ShadowQuality quality, uint32_t frame, bool instancing)
    {
        PassCount drawn;
        if (quality == ShadowQuality::Off && !needsClear_) return drawn;
        commandList.beginRegion("Shadows");
        commandList.beginRendering(*map_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        if (shadows_) {
            // The casters of each cascade in groups by mesh (or each its own), and where each group's matrices go: the groups of the first cascade, then the second's, and so on.
            groups_.clear();
            instanceData_.clear();
            for (uint32_t cascade = 0; cascade < shadows_->count; ++cascade) {
                cascadeGroups_[cascade] = static_cast<uint32_t>(groups_.size());
                const uint32_t firstGroup = static_cast<uint32_t>(groups_.size());
                const uint32_t firstInstance = static_cast<uint32_t>(instanceData_.size());
                groupIndex_.clear();
                casterGroup_.clear();
                for (const uint32_t index : cascadeCasters_[cascade]) {
                    uint32_t group = static_cast<uint32_t>(groups_.size());
                    bool isNew = true;
                    if (instancing) {
                        const uint32_t existing = groupIndex_.groupOf(keyOf(casters_[index].mesh, casters_[index].level), 0, isNew);
                        group = firstGroup + existing;
                    }
                    if (isNew) groups_.push_back({casters_[index].mesh, casters_[index].level, 0, 0, 0});
                    ++groups_[group].count;
                    casterGroup_.push_back(group);
                }
                uint32_t next = firstInstance;
                for (uint32_t g = firstGroup; g < groups_.size(); ++g) {
                    groups_[g].first = next;
                    groups_[g].cursor = 0;
                    next += groups_[g].count;
                }
                instanceData_.resize(next);
                const Mat4& viewProjection = shadows_->cascades[cascade].viewProjection;
                for (size_t i = 0; i < cascadeCasters_[cascade].size(); ++i) {
                    Group& group = groups_[casterGroup_[i]];
                    instanceData_[group.first + group.cursor++] = viewProjection * casters_[cascadeCasters_[cascade][i]].model; // worked out here, so the depths do not depend on how the casters are drawn
                }
            }
            cascadeGroups_[shadows_->count] = static_cast<uint32_t>(groups_.size());

            if (!instanceData_.empty()) {
                commandList.setPipeline(*pipeline_);
                commandList.setInstanceBuffer(instanceBuffers_.upload(frame, instanceData_.data(), instanceData_.size()));
                const uint32_t tile = shadows_->count > 1 ? map_->extent().width / 2 : map_->extent().width;
                for (uint32_t cascade = 0; cascade < shadows_->count; ++cascade) {
                    if (cascadeGroups_[cascade] == cascadeGroups_[cascade + 1]) continue; // nothing casts into this one
                    if (shadows_->count > 1) commandList.setViewport((cascade % 2) * tile, (cascade / 2) * tile, tile, tile);
                    for (uint32_t g = cascadeGroups_[cascade]; g < cascadeGroups_[cascade + 1]; ++g) {
                        const Group& group = groups_[g];
                        group.mesh->bind(commandList, group.level);
                        group.mesh->drawInstances(commandList, group.count, group.first, group.level);
                        ++drawn.drawCalls;
                        drawn.entitiesDrawn += group.count;
                        drawn.triangles += static_cast<uint64_t>(group.mesh->indexCount(group.level) / 3) * group.count;
                    }
                }
            }
            drawn.entitiesSeen = seen_;
        }
        commandList.endRendering();
        commandList.endRegion();
        needsClear_ = false;
        return drawn;
    }

} // Lens::Internal
