#include "engine/ShadowPass.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Lens::Internal {

    namespace {

        // How far, in pixels of the shadow map, the shader's lookup of a point can reach around it: the filter takes the pixels 1 away, and this is twice that, to be safe about rounding.
        constexpr float shadowFilterReach = 3.0f;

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

    void ShadowPass::prepare(ShadowQuality quality, const SceneImpl& scene, const AssetsImpl& assets, const FrameLights& lights, const Frustum* view)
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
            const Bounds placed = transformBounds(mesh->boundsMin(), mesh->boundsMax(), model);
            bounds.include(placed);
            casters_.push_back({model, mesh, placed});
        }
        const bool sunShines = lights.lightColor.x + lights.lightColor.y + lights.lightColor.z > 0.0f;
        if (sunShines && !bounds.empty()) {
            shadow_ = fitDirectionalShadow(bounds, {lights.lightDirection.x, lights.lightDirection.y, lights.lightDirection.z}, map_->extent().width);
            if (view != nullptr) cullToView(*view, lights);
        }
    }

    void ShadowPass::cullToView(const Frustum& view, const FrameLights& lights)
    {
        // The plane that is across the light, with two axes in it. A point in the world is, along the light, a place on this plane, and a shadow falls from where a thing is to where it ends up
        // without leaving its place on it.
        const Vec3 along = normalize(Vec3{lights.lightDirection.x, lights.lightDirection.y, lights.lightDirection.z});
        const Vec3 helper = std::fabs(along.y) < 0.99f ? Vec3::unitY() : Vec3::unitX();
        const Vec3 u = normalize(cross(along, helper));
        const Vec3 v = cross(along, u);

        // A view whose corners are not numbers (a matrix that could not be inverted) says nothing about what is seen: nothing is left out. (This has to be looked at first: std::min and std::max skip
        // a number that is not a number, and what is left of them would look like a view that sees nothing.)
        for (const Vec3& corner : view.corners()) {
            if (!std::isfinite(corner.x) || !std::isfinite(corner.y) || !std::isfinite(corner.z)) return;
        }

        // What the camera sees, on that plane: the box around its eight corners.
        float uMin = std::numeric_limits<float>::max(), uMax = std::numeric_limits<float>::lowest();
        float vMin = uMin, vMax = uMax;
        for (const Vec3& corner : view.corners()) {
            const float cu = dot(corner, u);
            const float cv = dot(corner, v);
            uMin = std::min(uMin, cu);
            uMax = std::max(uMax, cu);
            vMin = std::min(vMin, cv);
            vMax = std::max(vMax, cv);
        }
        // The shader looks a point up in the map moved along its normal, and takes the mean of 3 by 3 pixels around it: a caster that is a little outside the view can still be read there.
        const float margin = shadow_->normalOffset + shadowFilterReach * shadow_->texelWorldSize;
        uMin -= margin;
        uMax += margin;
        vMin -= margin;
        vMax += margin;

        std::erase_if(casters_, [&](const Caster& caster) {
            // The box of the caster on the plane: its middle, and how far the box reaches along each of the two axes.
            const Vec3 center = (caster.bounds.min + caster.bounds.max) * 0.5f;
            const Vec3 half = (caster.bounds.max - caster.bounds.min) * 0.5f;
            const float cu = dot(center, u), cv = dot(center, v);
            const float ru = std::fabs(u.x) * half.x + std::fabs(u.y) * half.y + std::fabs(u.z) * half.z;
            const float rv = std::fabs(v.x) * half.x + std::fabs(v.y) * half.y + std::fabs(v.z) * half.z;
            // Written so that a number that is not a number keeps the caster.
            return cu + ru < uMin || cu - ru > uMax || cv + rv < vMin || cv - rv > vMax;
        });
    }

    PassCount ShadowPass::record(Rhi::CommandList& commandList, ShadowQuality quality, uint32_t frame, bool instancing)
    {
        PassCount drawn;
        if (quality == ShadowQuality::Off && !needsClear_) return drawn;
        commandList.beginRegion("Shadows");
        commandList.beginRendering(*map_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        if (shadow_) {
            // The casters in groups by mesh (or each its own), and where each group's matrices go: the groups one after the other.
            groups_.clear();
            groupIndex_.clear();
            casterGroup_.clear();
            for (const Caster& caster : casters_) {
                uint32_t group = static_cast<uint32_t>(groups_.size());
                bool isNew = true;
                if (instancing) group = groupIndex_.groupOf(reinterpret_cast<uintptr_t>(caster.mesh), 0, isNew);
                if (isNew) groups_.push_back({caster.mesh, 0, 0, 0});
                ++groups_[group].count;
                casterGroup_.push_back(group);
            }
            uint32_t next = 0;
            for (Group& group : groups_) {
                group.first = next;
                group.cursor = 0;
                next += group.count;
            }
            instanceData_.resize(casters_.size());
            for (size_t i = 0; i < casters_.size(); ++i) {
                Group& group = groups_[casterGroup_[i]];
                instanceData_[group.first + group.cursor++] = shadow_->viewProjection * casters_[i].model; // worked out here, so the depths do not depend on how the casters are drawn
            }

            if (!casters_.empty()) {
                commandList.setPipeline(*pipeline_);
                commandList.setInstanceBuffer(instanceBuffers_.upload(frame, instanceData_.data(), instanceData_.size()));
                for (const Group& group : groups_) {
                    group.mesh->bind(commandList);
                    group.mesh->drawInstances(commandList, group.count, group.first);
                    ++drawn.drawCalls;
                    drawn.entitiesDrawn += group.count;
                    drawn.triangles += static_cast<uint64_t>(group.mesh->indexCount() / 3) * group.count;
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
