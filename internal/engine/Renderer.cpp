#include "engine/Renderer.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <stdexcept>
#include <string>
#include "engine/CameraMath.hpp"

namespace Lens::Internal {

    namespace {

        // What the scene is cleared to: the colour of the sky, in linear light.
        constexpr std::array<float, 4> background{0.02f, 0.02f, 0.05f, 1.0f};

    } // namespace

    Renderer::Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets, uint32_t samples) :
        device_(device),
        target_(target),
        assets_(assets),
        samples_(samples)
    {
        LENS_LOG_BEGIN(info, "Renderer::Renderer", device, target, assets, samples);
        if ((device.sampleCounts() & samples) == 0 || (samples & (samples - 1)) != 0) {
            throw std::invalid_argument("This device cannot anti-alias with " + std::to_string(samples) + " samples");
        }
        // Set 0 holds what is the same for the whole frame; set 1 (the material) comes from the assets.
        frameLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment},
            {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the shadow map
            {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the blurred cube of the environment
            {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the sky cube
        }});

        environmentBuilder_ = std::make_unique<EnvironmentBuilder>(device);
        Rhi::RenderTextureDesc emptyDesc;
        emptyDesc.cube = true;
        emptyDesc.colorFormat = Rhi::Format::Rgba16Float;
        emptyDesc.extent = {1, 1};
        emptyCube_ = device.createRenderTexture(emptyDesc);
        toneMap_ = std::make_unique<ToneMapPass>(device, target);
        createSceneTexture();
        createPipeline();

        // The shadow pass draws meshes with only their positions, seen from the sun, and nothing else: no bind groups, no colour.
        Rhi::PipelineDesc shadowPipeline;
        shadowPipeline.shader = "shadow";
        shadowPipeline.colorFormat = Rhi::Format::Undefined;
        shadowPipeline.depthFormat = Rhi::Format::Depth32Float;
        shadowPipeline.depthTest = true;
        shadowPipeline.depthWrite = true;
        shadowPipeline.cull = Rhi::CullMode::None; // thin and one-sided things cast shadows too
        shadowPipeline.vertexLayout.stride = sizeof(Vertex);
        shadowPipeline.vertexLayout.attributes = {{0, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position))}};
        shadowPipeline.pushConstantSize = sizeof(ShadowPush);
        shadowPipeline.pushConstantStages = Rhi::ShaderStage::Vertex;
        shadowPipeline_ = device.createPipeline(shadowPipeline);

        // One uniform buffer per frame in flight, so the CPU can write the next frame's data while the GPU
        // still reads the previous one.
        for (uint32_t i = 0; i < target.framesInFlight(); ++i) {
            FrameResources frame;
            frame.uniforms = device.createBuffer(
                    {sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
            frames_.push_back(std::move(frame));
        }
        createShadowMap(1); // no shadows yet: a map of one pixel, so that there is something to bind
        createFrameGroups();
        LENS_LOG_END(info, "Renderer::Renderer");
    }

    void Renderer::setSamples(uint32_t samples)
    {
        LENS_LOG_BEGIN(debug, "Renderer::setSamples", samples);
        if ((device_.sampleCounts() & samples) == 0 || (samples & (samples - 1)) != 0) {
            throw std::invalid_argument("This device cannot anti-alias with " + std::to_string(samples) + " samples");
        }
        samples_ = samples;
        LENS_LOG_END(debug, "Renderer::setSamples");
    }

    void Renderer::createShadowMap(uint32_t resolution)
    {
        LENS_LOG_BEGIN(debug, "Renderer::createShadowMap", resolution);
        Rhi::RenderTextureDesc desc;
        desc.extent = {resolution, resolution};
        desc.colorFormat = Rhi::Format::Undefined; // only depth
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f};
        // (The shader reads the stored depth with this sampler and compares it itself: the hardware's comparing samplers are not available on every
        // platform, MoltenVK for one.)
        shadowMap_ = device_.createRenderTexture(desc);
        shadowMapNeedsClear_ = true;
        LENS_LOG_END(debug, "Renderer::createShadowMap");
    }

    void Renderer::createFrameGroups()
    {
        LENS_LOG_BEGIN(debug, "Renderer::createFrameGroups");
        for (FrameResources& frame : frames_) {
            const Rhi::Texture* specular = boundEnvironment_ != nullptr ? &boundEnvironment_->specularCube() : emptyCube_.get();
            const Rhi::Texture* sky = boundEnvironment_ != nullptr ? &boundEnvironment_->skyCube() : emptyCube_.get();
            const Rhi::BindGroupEntry entries[] = {{0, frame.uniforms.get(), nullptr}, {1, nullptr, shadowMap_.get()}, {2, nullptr, specular}, {3, nullptr, sky}};
            frame.bindGroup = device_.createBindGroup(*frameLayout_, entries);
        }
        LENS_LOG_END(debug, "Renderer::createFrameGroups");
    }

    void Renderer::adaptShadowMap()
    {
        LENS_LOG_BEGIN(debug, "Renderer::adaptShadowMap");
        uint32_t wanted = 1; // no shadows: one pixel
        switch (shadowQuality_) {
            case ShadowQuality::Off: break;
            case ShadowQuality::Low: wanted = 1024; break;
            case ShadowQuality::Medium: wanted = 2048; break;
            case ShadowQuality::High: wanted = 4096; break;
        }
        if (shadowMap_->extent().width != wanted) {
            // Frames in flight still read the old map through their groups: wait before replacing them.
            device_.waitIdle();
            createShadowMap(wanted);
            createFrameGroups();
        }
        LENS_LOG_END(debug, "Renderer::adaptShadowMap");
    }

    void Renderer::createSceneTexture()
    {
        LENS_LOG_BEGIN(debug, "Renderer::createSceneTexture");
        Rhi::RenderTextureDesc desc;
        desc.extent = target_.extent();
        desc.colorFormat = sceneFormat(); // HDR: light is kept as it is, however bright, and the tone mapping pass brings it into 0..1
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.samples = samples_;
        scene_ = device_.createRenderTexture(desc);
        toneMap_->setSource(*scene_);
        LENS_LOG_END(debug, "Renderer::createSceneTexture");
    }

    void Renderer::createPipeline()
    {
        LENS_LOG_BEGIN(debug, "Renderer::createPipeline");
        pipelineSamples_ = samples_;
        for (const bool blended : {false, true}) {
            for (const bool doubleSided : {false, true}) {
                pipelines_[blended][doubleSided] = device_.createPipeline({
                    .shader = "mesh",
                    .colorFormat = scene_->colorFormat(),
                    .depthFormat = scene_->depthFormat(),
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
        // The background: one triangle at the far end of the depth range, so it shows wherever nothing nearer was drawn.
        Rhi::PipelineDesc sky;
        sky.shader = "sky";
        sky.colorFormat = scene_->colorFormat();
        sky.depthFormat = scene_->depthFormat();
        sky.depthTest = true;
        sky.depthWrite = false;
        sky.cull = Rhi::CullMode::None;
        sky.vertexLayout.none = true;
        sky.samples = pipelineSamples_;
        sky.bindGroupLayouts = {frameLayout_.get()};
        sky.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        skyPipeline_ = device_.createPipeline(sky);
        LENS_LOG_END(debug, "Renderer::createPipeline");
    }

    const Rhi::Pipeline& Renderer::pipelineFor(const Material& material) const noexcept
    {
        LENS_LOG_BEGIN(trace, "Renderer::pipelineFor", material);
        LENS_RETURN(trace, "Renderer::pipelineFor", *pipelines_[material.alphaMode() == AlphaMode::Blend][material.doubleSided()]);
    }

    void Renderer::adaptScene()
    {
        LENS_LOG_BEGIN(debug, "Renderer::adaptScene");
        const Rhi::Extent extent = target_.extent();
        const bool resized = scene_->extent() != extent;
        const bool samplesChanged = samples_ != pipelineSamples_;
        const bool formatChanged = scene_->colorFormat() != sceneFormat();
        if (!resized && !samplesChanged && !formatChanged) {
            LENS_RETURN_VOID(debug, "Renderer::adaptScene");
        }
        // Frames still in flight use the old image and pipelines, so wait before replacing them. The debug lines are made again (with a pipeline for
        // the new image) the next time they are drawn; the overlay draws into the target, which did not change.
        device_.waitIdle();
        createSceneTexture();
        if (samplesChanged || formatChanged) {
            createPipeline();
            debug_.reset();
        }
        LENS_LOG_END(debug, "Renderer::adaptScene");
    }

    Camera Renderer::cameraOf(const SceneImpl& scene) const
    {
        LENS_LOG_BEGIN(trace, "Renderer::cameraOf", scene);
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
        LENS_RETURN(trace, "Renderer::cameraOf", camera);
    }

    void Renderer::updateUniforms(uint32_t frame, const Camera& camera, const FrameLights& lights, const DirectionalShadow* shadow, const Environment* environment)
    {
        LENS_LOG_BEGIN(trace, "Renderer::updateUniforms", frame, camera, lights, shadow, environment);
        const Rhi::Extent extent = target_.extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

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
        if (shadow != nullptr) {
            uniforms.lightViewProjection = shadow->viewProjection;
            uniforms.shadowParams = {1.0f, 1.0f / static_cast<float>(shadowMap_->extent().width), shadow->depthBias, shadow->normalOffset};
        }
        uniforms.cameraPosition = {camera.position.x, camera.position.y, camera.position.z, 1.0f};
        uniforms.inverseViewProjection = (uniforms.projection * uniforms.view).inverse();
        if (environment != nullptr) {
            uniforms.environmentParams = {1.0f, static_cast<float>(environmentSpecularLevels - 1), 1.0f, 1.0f};
            for (size_t i = 0; i < 9; ++i) {
                const Vec3& term = environment->sh().terms[i];
                uniforms.skyCoefficients[i] = {term.x, term.y, term.z, 0.0f};
            }
        }
        frames_[frame].uniforms->write(&uniforms, sizeof(uniforms));
        LENS_LOG_END(trace, "Renderer::updateUniforms");
    }

    RenderStats Renderer::drawFrame(const SceneImpl& scene, const OverlayFrame* overlay, const std::vector<DebugVertex>* debugLines)
    {
        LENS_LOG_BEGIN(trace, "Renderer::drawFrame", scene, overlay, debugLines);
        using Clock = std::chrono::steady_clock;
        const auto milliseconds = [](Clock::time_point from, Clock::time_point to) {
            return std::chrono::duration<double, std::milli>(to - from).count();
        };

        RenderStats stats;
        const auto start = Clock::now();
        Rhi::CommandList* commandList = target_.beginFrame();
        const auto acquired = Clock::now();
        stats.acquireMs = milliseconds(start, acquired);
        if (commandList == nullptr) {
            { LENS_LOG_END(trace, "Renderer::drawFrame", stats); return stats; } // minimized or being resized: skip this frame
        }

        adaptScene(); // after beginFrame: the target may have been rebuilt for a new window size
        adaptShadowMap();
        Environment* environment = environmentLighting_ ? assets_.environment(scene.environment()) : nullptr;
        if (environment != boundEnvironment_) {
            device_.waitIdle(); // frames in flight still read the cubes the groups point to
            boundEnvironment_ = environment;
            createFrameGroups();
        }
        const uint32_t frame = target_.frameIndex();
        const Camera camera = cameraOf(scene);
        const Vec3 cameraPosition = camera.position;
        const FrameLights lights = gatherLights(scene, camera.position);

        // The shadow casters: everything drawn that is not see-through, and the box around them, which the sun's view is fitted to.
        struct Caster {
            const Transform* transform;
            const MeshRenderer* renderer;
        };
        std::vector<Caster> casters;
        Bounds casterBounds;
        if (shadowQuality_ != ShadowQuality::Off) {
            for (const auto [entity, transform, renderer] : scene.registry().view<const Transform, const MeshRenderer>().each()) {
                if (!renderer.mesh.valid()) continue;
                if (assets_.material(renderer.material.valid() ? renderer.material : assets_.defaultMaterial()).alphaMode() == AlphaMode::Blend) continue;
                const Mesh& mesh = assets_.mesh(renderer.mesh);
                casterBounds.include(transformBounds(mesh.boundsMin(), mesh.boundsMax(), transform.matrix()));
                casters.push_back({&transform, &renderer});
            }
        }
        const bool sunShines = lights.lightColor.x + lights.lightColor.y + lights.lightColor.z > 0.0f;
        DirectionalShadow shadow;
        const bool shadowsOn = shadowQuality_ != ShadowQuality::Off && sunShines && !casterBounds.empty();
        if (shadowsOn) {
            shadow = fitDirectionalShadow(casterBounds, {lights.lightDirection.x, lights.lightDirection.y, lights.lightDirection.z}, shadowMap_->extent().width);
        }
        updateUniforms(frame, camera, lights, shadowsOn ? &shadow : nullptr, environment);

        // Named regions: capture tools show them, and the GPU time of each is measured. "Frame" is all of it.
        commandList->beginRegion("Frame");

        // The cubes of the environment are drawn once; the empty cube (bound when there is no environment) is cleared once.
        if (emptyCubeNeedsClear_) {
            environmentBuilder_->clear(*emptyCube_, *commandList);
            emptyCubeNeedsClear_ = false;
        }
        if (environment != nullptr) environmentBuilder_->build(*environment, *commandList);

        // The shadow map: with shadows on it is drawn every frame (cleared to "nothing in the way", then the casters); without, the one-pixel
        // map is cleared once, so that it can be read like a real one.
        if (shadowQuality_ != ShadowQuality::Off || shadowMapNeedsClear_) {
            commandList->beginRegion("Shadows");
            commandList->beginRendering(*shadowMap_, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
            if (shadowsOn) {
                commandList->setPipeline(*shadowPipeline_);
                for (const Caster& caster : casters) {
                    const ShadowPush push{shadow.viewProjection * caster.transform->matrix()};
                    commandList->pushConstants(&push, sizeof(push));
                    assets_.mesh(caster.renderer->mesh).draw(*commandList);
                }
            }
            commandList->endRendering();
            commandList->endRegion();
            shadowMapNeedsClear_ = false;
        }

        commandList->beginRegion("Scene");
        commandList->beginRendering(*scene_, {background, 1.0f});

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
        // The sky, behind everything opaque; what is seen through glass is the sky too, so it comes before the blended ones.
        if (environment != nullptr) {
            commandList->setPipeline(*skyPipeline_);
            commandList->setBindGroup(0, *frames_[frame].bindGroup);
            commandList->draw(3);
            boundPipeline = nullptr;
            boundMaterial = nullptr;
        }
        std::stable_sort(blended.begin(), blended.end(), [](const Blended& a, const Blended& b) { return a.distance > b.distance; });
        for (const Blended& item : blended) {
            draw(*item.transform, *item.renderer);
        }

        // Debug lines, in the world: after the scene, so they are tested against its depth (and tone mapped with it).
        if (debugLines != nullptr && debugLines->size() >= 2) {
            if (!debug_) debug_ = std::make_unique<DebugRenderer>(device_, *scene_, target_.framesInFlight(), *frameLayout_);
            commandList->beginRegion("Debug lines");
            debug_->draw(*commandList, frame, *debugLines, *frames_[frame].bindGroup);
            commandList->endRegion();
        }
        commandList->endRendering(); // the scene image is now readable
        commandList->endRegion();    // Scene

        // The picture: the scene image through the exposure and the tone curve, into the target.
        commandList->beginRegion("Tone mapping");
        commandList->beginRendering({background, 1.0f}); // the triangle covers all of it; the null backend, which draws nothing, shows this colour
        // Without HDR the scene image is 8 bits: whatever is above 1 is already gone, so there is nothing for a curve or an exposure to work on.
        toneMap_->draw(*commandList, hdr_ ? exposureStops_ : 0.0f, hdr_ ? toneMapper_ : ToneMapper::Linear);
        commandList->endRegion();

        // The overlay goes last, so it is on top of everything, and is not tone mapped.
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
