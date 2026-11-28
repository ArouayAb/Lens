#include "engine/passes/ScenePass.hpp"

#include <algorithm>
#include "engine/frame/FrameUniforms.hpp"
#include "engine/materials/MaterialUniforms.hpp"
#include <entt/entt.hpp>
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        // HDR: light is kept as it is, however bright, and the tone mapping pass brings it into 0..1. Without HDR the image is 8 bits.
        Rhi::Format imageFormat(const RenderSettings& settings)
        {
            return settings.hdr ? Rhi::Format::Rgba16Float : Rhi::Format::Rgba8Srgb;
        }

    } // namespace

    ScenePass::ScenePass(Rhi::Device& device, const AssetsImpl& assets, const Rhi::BindGroupLayout& frameLayout, uint32_t framesInFlight, Rhi::Extent extent,
                         const RenderSettings& settings) :
        device_(device), assets_(assets), frameLayout_(frameLayout), framesInFlight_(framesInFlight), instanceBuffers_(device, framesInFlight, sizeof(SceneInstance)), motionBuffers_(device, framesInFlight, sizeof(MotionInstance))
    {
        createImage(extent, settings);
        createPipelines(settings);
    }

    void ScenePass::createImage(Rhi::Extent extent, const RenderSettings& settings)
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = extent;
        desc.colorFormat = imageFormat(settings);
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.samples = settings.samples;
        image_ = device_.createRenderTexture(desc);
    }

    void ScenePass::createPipelines(const RenderSettings& settings)
    {
        pipelineSamples_ = settings.samples;
        for (const bool blended : {false, true}) {
            for (const bool doubleSided : {false, true}) {
                pipelines_[blended][doubleSided] = device_.createPipeline({
                    .shader = "mesh",
                    .colorFormat = image_->colorFormat(),
                    .depthFormat = image_->depthFormat(),
                    .depthTest = true,
                    .depthWrite = !blended, // what is seen through glass must not be hidden by the glass
                    .cull = doubleSided ? Rhi::CullMode::None : Rhi::CullMode::Back,
                    .instanceLayout = sceneInstanceLayout(), // the model matrix and the fade of each instance
                    .blend = blended ? Rhi::BlendMode::Alpha : Rhi::BlendMode::None,
                    .samples = pipelineSamples_,
                    .bindGroupLayouts = {&frameLayout_, &assets_.materialLayout()},
                    // Checked against the blocks in the shaders when the pipeline is made.
                    .uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}, {1, 0, sizeof(MaterialUniforms)}},
                });
            }
        }
        // The background: one triangle at the far end of the depth range, so it shows wherever nothing nearer was drawn.
        Rhi::PipelineDesc sky;
        sky.shader = "sky";
        sky.colorFormat = image_->colorFormat();
        sky.depthFormat = image_->depthFormat();
        sky.depthTest = true;
        sky.depthWrite = false;
        sky.cull = Rhi::CullMode::None;
        sky.vertexLayout.none = true;
        sky.samples = pipelineSamples_;
        sky.bindGroupLayouts = {&frameLayout_};
        sky.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        skyPipeline_ = device_.createPipeline(sky);
    }

    const Rhi::Pipeline& ScenePass::pipelineFor(const Material& material) const noexcept
    {
        return *pipelines_[material.alphaMode() == AlphaMode::Blend][material.doubleSided()];
    }

    bool ScenePass::adapt(Rhi::Extent extent, const RenderSettings& settings)
    {
        const bool resized = image_->extent() != extent;
        const bool samplesChanged = settings.samples != pipelineSamples_;
        const bool formatChanged = image_->colorFormat() != imageFormat(settings);
        if (!resized && !samplesChanged && !formatChanged) return false;

        // Frames still in flight use the old image and pipelines, so wait before replacing them. The debug lines are made again (with a pipeline for the
        // new image) the next time they are drawn; the overlay draws into the target, which did not change.
        device_.waitIdle();
        createImage(extent, settings);
        LENS_LOG(info, "Scene image made again: {}x{}, {} samples, {}", extent.width, extent.height, settings.samples, settings.hdr ? "HDR" : "8 bits");
        if (samplesChanged || formatChanged) {
            createPipelines(settings);
            debug_.reset();
        }
        return true;
    }

    void ScenePass::prepare(const SceneImpl& scene, const Frame& frame)
    {
        seen_ = 0;
        // What the things of the scene are, before anything is drawn: the opaque ones in groups (or each its own), the blended ones in a list. The lists are kept from frame to frame.
        blended_.clear();
        items_.clear();
        groups_.clear();
        groupIndex_.clear();
        // Whether anyone reads what the pass chooses (the topics are on): a test of one local for each thing, and nothing more while they are Off.
        const bool telling = frame.topics != nullptr && (frame.topics->cull->on() || frame.topics->lod->on());
        for (const auto [entity, renderer] : scene.registry().view<const MeshRenderer>().each()) {
            const Mesh* mesh = assets_.tryMesh(renderer.mesh); // null for a mesh that was released: that entity is not drawn
            if (mesh == nullptr) continue;
            ++seen_;
            const Mat4 model = scene.worldMatrixOf(entity);
            // What is entirely outside the view is not drawn at all: no state is bound for it, nothing is written, no draw is recorded. The box is the mesh's, placed as the entity is.
            if (frame.frustum != nullptr && !frame.frustum->intersects(transformBounds(mesh->boundsMin(), mesh->boundsMax(), model))) continue;
            const Material& material = assets_.materialOrDefault(renderer.material);
            Mat4 previous = model;
            if (frame.motion && material.alphaMode() != AlphaMode::Blend) { // the glass is not in the depth and velocity pass
                const size_t slot = static_cast<size_t>(entt::to_entity(entity));
                if (slot >= previousModels_.size()) previousModels_.resize(slot + 1);
                PreviousModel& last = previousModels_[slot];
                if (last.frame != 0 && last.frame + 1 == frame.number) previous = last.model; // drawn in the frame before: it moved from there
                last = {model, frame.number};
            }
            const LodChoice choice = lodChoiceFor(*mesh, model, frame.lod);
            if (telling) recordSceneChoice(*frame.topics, static_cast<uint32_t>(entt::to_integral(entity)), choice);
            if (material.alphaMode() == AlphaMode::Blend) { // glass is not dithered: it takes the nearer of the two levels
                blended_.push_back({model, mesh, &material, length(model[3].xyz() - frame.cameraPosition), choice.weight > 0.5f ? choice.next : choice.level});
                continue;
            }
            // One thing, or two while it changes level: the finer one with the pixels the coarser one does not take.
            const auto addItem = [&](size_t level, float fade) {
                uint32_t group = static_cast<uint32_t>(groups_.size());
                bool isNew = true;
                if (frame.instancing) group = groupIndex_.groupOf(keyOf(mesh, level), reinterpret_cast<uintptr_t>(&material), isNew);
                if (isNew) groups_.push_back({mesh, level, &material, 0, 0, 0});
                ++groups_[group].count;
                items_.push_back({model, previous, group, fade});
            };
            if (choice.fading()) {
                addItem(choice.level, fadeOut(choice.weight));
                addItem(choice.next, fadeIn(choice.weight));
            } else {
                addItem(choice.level, 1.0f);
            }
        }

        // The blended things, farthest first, because each needs what is behind it already in the image.
        std::stable_sort(blended_.begin(), blended_.end(), [](const Blended& a, const Blended& b) { return a.distance > b.distance; });

        // The matrices of the frame, in the order they are drawn: the groups one after the other (each group's members together), then the blended things. A group's matrices start where the one
        // before it ended.
        uint32_t next = 0;
        for (Group& group : groups_) {
            group.first = next;
            group.cursor = 0;
            next += group.count;
        }
        instanceData_.resize(items_.size() + blended_.size());
        if (frame.motion) motionData_.resize(items_.size());
        for (const OpaqueItem& item : items_) {
            Group& group = groups_[item.group];
            const uint32_t slot = group.first + group.cursor++;
            instanceData_[slot] = {item.model, {item.fade, 0.0f, 0.0f, 0.0f}};
            if (frame.motion) motionData_[slot] = {item.model, item.previous, {item.fade, 0.0f, 0.0f, 0.0f}};
        }
        for (size_t i = 0; i < blended_.size(); ++i) instanceData_[items_.size() + i] = {blended_[i].model, {1.0f, 0.0f, 0.0f, 0.0f}};
        motionBuffer_ = frame.motion && !motionData_.empty() ? &motionBuffers_.upload(frame.index, motionData_.data(), motionData_.size()) : nullptr;
        instanceBuffer_ = instanceData_.empty() ? nullptr : &instanceBuffers_.upload(frame.index, instanceData_.data(), instanceData_.size());
        motion_ = frame.motion;
        prepared_ = true;
    }

    PassCount ScenePass::recordDepthNormals(Rhi::CommandList& commandList, const Rhi::Pipeline& pipeline, const Rhi::BindGroup& group, bool withMotion)
    {
        PassCount drawn;
        if (!prepared_) throw std::logic_error("ScenePass::recordDepthNormals needs prepare first");
        if (withMotion && !motion_) throw std::logic_error("ScenePass::recordDepthNormals with the motion needs prepare with the motion on");
        const Rhi::Buffer* buffer = withMotion ? motionBuffer_ : instanceBuffer_;
        if (buffer == nullptr) return drawn; // nothing to draw
        commandList.setPipeline(pipeline);
        commandList.setBindGroup(0, group);
        commandList.setInstanceBuffer(*buffer);
        for (const Group& g : groups_) {
            if (g.material->alphaMode() == AlphaMode::Mask) continue; // cut-outs are not in the depth: what is behind the holes must not be occluded by the whole of the quad
            const MaterialDesc& look = g.material->description();
            // How much the surface reflects: what a metal or a smooth thing gives back (a plain rough thing: nothing). The reflection at a slant is more, which the reflection pass adds.
            const float smooth = 1.0f - look.roughness;
            const float reflectivity = (0.04f + 0.96f * look.metallic) * smooth * smooth;
            commandList.pushConstants(&reflectivity, sizeof(reflectivity));
            g.mesh->bind(commandList, g.level);
            g.mesh->drawInstances(commandList, g.count, g.first, g.level);
            ++drawn.drawCalls;
            drawn.entitiesDrawn += g.count;
            drawn.triangles += static_cast<uint64_t>(g.mesh->indexCount(g.level) / 3) * g.count;
        }
        drawn.entitiesSeen = seen_;
        return drawn;
    }

    ParticlePass& ScenePass::particlePass()
    {
        if (!particles_) particles_ = std::make_unique<ParticlePass>(device_, frameLayout_, framesInFlight_);
        return *particles_;
    }

    ScenePass::Drawn ScenePass::record(Rhi::CommandList& commandList, const SceneImpl& scene, const Frame& frame)
    {
        Drawn drawn;
        if (!prepared_) prepare(scene, frame);
        prepared_ = false; // the next frame prepares again
        drawn.entitiesSeen = seen_;
        commandList.beginRegion("Scene");
        commandList.beginRendering(*image_, {backgroundColor, 1.0f});
        if (instanceBuffer_ != nullptr) commandList.setInstanceBuffer(*instanceBuffer_);

        const Rhi::Pipeline* boundPipeline = nullptr;
        const Rhi::BindGroup* boundMaterial = nullptr;
        const Mesh* boundMesh = nullptr;
        size_t boundLevel = 0;

        // `count` instances of the mesh with the material, whose matrices are at `first` and after it.
        const auto draw = [&](const Mesh& mesh, size_t level, const Material& material, uint32_t count, uint32_t first) {
            const Rhi::Pipeline& pipeline = pipelineFor(material);
            if (&pipeline != boundPipeline) {
                commandList.setPipeline(pipeline);
                commandList.setBindGroup(0, frame.group);
                boundPipeline = &pipeline;
                boundMaterial = nullptr; // the bind groups are compatible, but binding again is cheap and keeps the rule simple
            }
            if (&material.bindGroup() != boundMaterial) {
                commandList.setBindGroup(1, material.bindGroup());
                boundMaterial = &material.bindGroup();
            }
            if (&mesh != boundMesh || level != boundLevel) {
                mesh.bind(commandList, level);
                boundMesh = &mesh;
                boundLevel = level;
            }
            mesh.drawInstances(commandList, count, first, level);
            ++drawn.drawCalls;
            drawn.entitiesDrawn += count;
            drawn.triangles += static_cast<uint64_t>(mesh.indexCount(level) / 3) * count;
        };

        for (const Group& group : groups_) draw(*group.mesh, group.level, *group.material, group.count, group.first);
        // The sky, behind everything opaque; what is seen through glass is the sky too, so it comes before the blended ones.
        if (frame.sky) {
            commandList.setPipeline(*skyPipeline_);
            commandList.setBindGroup(0, frame.group);
            commandList.draw(3);
            boundPipeline = nullptr;
            boundMaterial = nullptr;
        }
        for (size_t i = 0; i < blended_.size(); ++i) draw(*blended_[i].mesh, blended_[i].level, *blended_[i].material, 1, static_cast<uint32_t>(items_.size() + i));

        // The particles: tested against the depth of everything above, and put over the glass (their own blend decides what they do with what is behind).
        particlesDrawn_ = {};
        if (frame.particles != nullptr && !frame.particles->batches.empty()) {
            particlePass().adapt(*image_);
            commandList.beginRegion("Particles");
            particlesDrawn_ = particlePass().record(commandList, frame.index, frame.group, *frame.particles);
            commandList.endRegion();
        }

        // Debug lines, in the world: after the scene, so they are tested against its depth (and tone mapped with it).
        if (frame.debugLines != nullptr && frame.debugLines->size() >= 2) {
            if (!debug_) debug_ = std::make_unique<DebugRenderer>(device_, *image_, framesInFlight_, frameLayout_);
            commandList.beginRegion("Debug lines");
            debug_->draw(commandList, frame.index, *frame.debugLines, frame.group);
            commandList.endRegion();
        }
        commandList.endRendering(); // the scene image is now readable
        commandList.endRegion();    // Scene
        return drawn;
    }

} // Lens::Internal
