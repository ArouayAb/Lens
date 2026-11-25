#include "engine/Renderer.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <chrono>
#include "engine/CameraMath.hpp"

namespace Lens::Internal {

    Renderer::Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets) :
        device_(device),
        target_(target),
        assets_(assets)
    {
        LENS_LOG_BEGIN(info, "Renderer::Renderer", device, target, assets);
        // Set 0 holds what is the same for the whole frame; set 1 (the material) comes from the assets.
        frameLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment},
        }});

        createPipeline();

        // One uniform buffer per frame in flight, so the CPU can write the next frame's data while the GPU
        // still reads the previous one.
        for (uint32_t i = 0; i < target.framesInFlight(); ++i) {
            FrameResources frame;
            frame.uniforms = device.createBuffer(
                    {sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
            const Rhi::BindGroupEntry entry{0, frame.uniforms.get(), nullptr};
            frame.bindGroup = device.createBindGroup(*frameLayout_, {&entry, 1});
            frames_.push_back(std::move(frame));
        }
        LENS_LOG_END(info, "Renderer::Renderer");
    }

    void Renderer::createPipeline()
    {
        LENS_LOG_BEGIN(debug, "Renderer::createPipeline");
        pipelineSamples_ = target_.samples();
        for (const bool blended : {false, true}) {
            for (const bool doubleSided : {false, true}) {
                pipelines_[blended][doubleSided] = device_.createPipeline({
                    .shader = "mesh",
                    .colorFormat = target_.colorFormat(),
                    .depthFormat = target_.depthFormat(),
                    .depthTest = true,
                    .depthWrite = !blended, // what is seen through glass must not be hidden by the glass
                    .cull = doubleSided ? Rhi::CullMode::None : Rhi::CullMode::Back,
                    .blend = blended ? Rhi::BlendMode::Alpha : Rhi::BlendMode::None,
                    .samples = pipelineSamples_,
                    .bindGroupLayouts = {frameLayout_.get(), &assets_.materialLayout()},
                    // Checked against the blocks in the shaders when the pipeline is made.
                    .uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}, {1, 0, sizeof(MaterialUniforms)}},
                    .pushConstantSize = sizeof(MeshPushConstants),
                    .pushConstantStages = Rhi::ShaderStage::Vertex,
                });
            }
        }
        LENS_LOG_END(debug, "Renderer::createPipeline");
    }

    const Rhi::Pipeline& Renderer::pipelineFor(const Material& material) const noexcept
    {
        LENS_LOG_BEGIN(trace, "Renderer::pipelineFor", material);
        LENS_RETURN(trace, "Renderer::pipelineFor", *pipelines_[material.alphaMode() == AlphaMode::Blend][material.doubleSided()]);
    }

    void Renderer::adaptToTargetSamples()
    {
        LENS_LOG_BEGIN(debug, "Renderer::adaptToTargetSamples");
        if (target_.samples() == pipelineSamples_) {
            LENS_RETURN_VOID(debug, "Renderer::adaptToTargetSamples");
        }
        // The anti-aliasing changed: frames still in flight use the old pipelines, so wait before replacing them. The overlay is made again
        // (with a pipeline for the new count) the next time it is drawn.
        device_.waitIdle();
        createPipeline();
        overlay_.reset();
        debug_.reset();
        LENS_LOG_END(debug, "Renderer::adaptToTargetSamples");
    }

    Vec3 Renderer::updateUniforms(uint32_t frame, const SceneImpl& scene)
    {
        LENS_LOG_BEGIN(trace, "Renderer::updateUniforms", frame, scene);
        const Rhi::Extent extent = target_.extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

        // The camera: the scene's active camera entity, or a default viewpoint when there is none.
        Camera camera;
        const EntityId cameraEntity = scene.activeCamera();
        if (scene.hasCamera(cameraEntity)) {
            const Transform& transform = scene.transform(cameraEntity);
            const CameraSettings settings = scene.camera(cameraEntity);
            camera.position = transform.position;
            camera.target = transform.position + transform.forward();
            camera.up = transform.up();
            camera.fovY = settings.fovY;
            camera.nearPlane = settings.nearPlane;
            camera.farPlane = settings.farPlane;
        }

        // The lights: the sun, the ambient light and the point lights nearest to the camera.
        const FrameLights lights = gatherLights(scene, camera.position);

        FrameUniforms uniforms{};
        uniforms.view = camera.view();
        uniforms.projection = camera.projection(aspect);
        uniforms.lightDirection = lights.lightDirection;
        uniforms.lightColor = lights.lightColor;
        uniforms.ambient = lights.ambient;
        uniforms.pointLightCount = lights.pointLightCount;
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            uniforms.pointLights[i] = lights.pointLights[i];
        }
        frames_[frame].uniforms->write(&uniforms, sizeof(uniforms));
        LENS_RETURN(trace, "Renderer::updateUniforms", camera.position);
    }

    RenderStats Renderer::drawFrame(const SceneImpl& scene, const OverlayFrame* overlay, const std::vector<DebugVertex>* debugLines)
    {
        LENS_LOG_BEGIN(trace, "Renderer::drawFrame", scene, overlay, debugLines);
        using Clock = std::chrono::steady_clock;
        const auto milliseconds = [](Clock::time_point from, Clock::time_point to) {
            return std::chrono::duration<double, std::milli>(to - from).count();
        };

        adaptToTargetSamples();

        RenderStats stats;
        const auto start = Clock::now();
        Rhi::CommandList* commandList = target_.beginFrame();
        const auto acquired = Clock::now();
        stats.acquireMs = milliseconds(start, acquired);
        if (commandList == nullptr) {
            { LENS_LOG_END(trace, "Renderer::drawFrame", stats); return stats; } // minimized or being resized: skip this frame
        }

        const uint32_t frame = target_.frameIndex();
        const Vec3 cameraPosition = updateUniforms(frame, scene);

        // Named regions: capture tools show them, and the GPU time of each is measured. "Frame" is all of it.
        commandList->beginRegion("Frame");
        commandList->beginRendering({{0.02f, 0.02f, 0.05f, 1.0f}, 1.0f});
        commandList->beginRegion("Scene");

        // Draw everything that has a place and a mesh. The depth buffer sorts out what hides what, so the order of the opaque objects does not
        // matter. Blended ones are drawn afterwards, farthest first, because each needs what is behind it already on the screen.
        // State is only set again when it changes.
        const Rhi::Pipeline* boundPipeline = nullptr;
        const Rhi::BindGroup* boundMaterial = nullptr;
        struct Blended {
            const Transform* transform;
            const MeshRenderer* renderer;
            float distance;
        };
        std::vector<Blended> blended;

        const auto draw = [&](const Transform& transform, const MeshRenderer& renderer) {
            const Material& material = assets_.material(renderer.material.valid() ? renderer.material : assets_.defaultMaterial());
            const Rhi::Pipeline& pipeline = pipelineFor(material);
            if (&pipeline != boundPipeline) {
                commandList->setPipeline(pipeline);
                commandList->setBindGroup(0, *frames_[frame].bindGroup);
                boundPipeline = &pipeline;
                boundMaterial = nullptr; // the bind groups are compatible, but binding again is cheap and keeps the rule simple
            }
            if (&material.bindGroup() != boundMaterial) {
                commandList->setBindGroup(1, material.bindGroup());
                boundMaterial = &material.bindGroup();
            }
            const MeshPushConstants push{transform.matrix()};
            commandList->pushConstants(&push, sizeof(push));
            const Mesh& mesh = assets_.mesh(renderer.mesh);
            mesh.draw(*commandList);
            ++stats.drawCalls;
            stats.triangles += mesh.indexCount() / 3;
        };

        for (const auto [entity, transform, renderer] : scene.registry().view<const Transform, const MeshRenderer>().each()) {
            if (!renderer.mesh.valid()) {
                continue;
            }
            const Material& material = assets_.material(renderer.material.valid() ? renderer.material : assets_.defaultMaterial());
            if (material.alphaMode() == AlphaMode::Blend) {
                blended.push_back({&transform, &renderer, length(transform.position - cameraPosition)});
            } else {
                draw(transform, renderer);
            }
        }
        std::stable_sort(blended.begin(), blended.end(), [](const Blended& a, const Blended& b) { return a.distance > b.distance; });
        for (const Blended& item : blended) {
            draw(*item.transform, *item.renderer);
        }
        commandList->endRegion(); // Scene

        // Debug lines, in the world: after the scene, so they are tested against its depth.
        if (debugLines != nullptr && debugLines->size() >= 2) {
            if (!debug_) debug_ = std::make_unique<DebugRenderer>(device_, target_, *frameLayout_);
            commandList->beginRegion("Debug lines");
            debug_->draw(*commandList, frame, *debugLines, *frames_[frame].bindGroup);
            commandList->endRegion();
        }

        // The overlay goes last, so it is on top of everything.
        if (overlay != nullptr && overlay->collector != nullptr && overlay->info != nullptr) {
            if (!overlay_) overlay_ = std::make_unique<OverlayRenderer>(device_, target_);
            overlayBuilder_.clear();
            buildOverlay(overlayBuilder_, *overlay->collector, *overlay->info,
                         overlay_->font(overlayFontHeight(overlay->contentScale, overlay->overlayScale)));
            commandList->beginRegion("Overlay");
            overlay_->draw(*commandList, frame, target_.extent(), overlayBuilder_);
            commandList->endRegion();
        }

        commandList->endRendering();
        commandList->endRegion(); // Frame
        const auto recorded = Clock::now();
        stats.recordMs = milliseconds(acquired, recorded);
        target_.endFrame();
        stats.presentMs = milliseconds(recorded, Clock::now());
        { LENS_LOG_END(trace, "Renderer::drawFrame", stats); return stats; }
    }

} // Lens::Internal
