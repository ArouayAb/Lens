#include "engine/render/Renderer.hpp"
#include "util/diagnostics/Log.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>
#include "engine/frame/CameraMath.hpp"
#include "engine/frame/TaaMath.hpp"
#include "engine/canvas/CanvasLayout.hpp"

namespace Lens::Internal {

    namespace {

        // A sample count is one of 1, 2, 4 and 8, and one the device can do.
        void requireSamples(const Rhi::Device& device, uint32_t samples)
        {
            if ((device.sampleCounts() & samples) == 0 || (samples & (samples - 1)) != 0) {
                throw std::invalid_argument("This device cannot anti-alias with " + std::to_string(samples) + " samples");
            }
        }

        // Of the rectangles of the overlay renderer, this many are kept for the developer overlay (it needs about 800).
        constexpr size_t overlayReserve = 1024;

    } // namespace

    Renderer::Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets, const RenderSettings& settings) :
        device_(device),
        target_(target),
        assets_(assets),
        settings_(settings)
    {
        requireSamples(device, settings.samples);
        // Set 0 holds what is the same for the whole frame; set 1 (the material) comes from the assets.
        frameLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment},
            {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the shadow map
            {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the blurred cube of the environment
            {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the sky cube
            {4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the ambient occlusion
            {5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the light probes
            {6, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, // the global illumination
        }});
        uniformsLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment}}});

        environmentBuilder_ = std::make_unique<EnvironmentBuilder>(device);
        Rhi::RenderTextureDesc emptyDesc;
        emptyDesc.cube = true;
        emptyDesc.colorFormat = Rhi::Format::Rgba16Float;
        emptyDesc.extent = {1, 1};
        emptyCube_ = device.createRenderTexture(emptyDesc);
        Rhi::RenderTextureDesc aoDesc;
        aoDesc.colorFormat = Rhi::Format::Rgba8Unorm;
        aoDesc.extent = {1, 1};
        emptyAo_ = device.createRenderTexture(aoDesc);
        boundAo_ = emptyAo_.get();
        Rhi::RenderTextureDesc giDesc;
        giDesc.colorFormat = Rhi::Format::Rgba16Float;
        giDesc.extent = {1, 1};
        emptyGi_ = device.createRenderTexture(giDesc);
        boundGi_ = emptyGi_.get();
        const uint8_t noProbe[4] = {0, 0, 0, 0};
        Rhi::TextureDesc probeDesc;
        probeDesc.width = probeDesc.height = 1;
        probeDesc.format = Rhi::Format::Rgba8Unorm;
        probeDesc.mipLevels = 1;
        emptyProbes_ = device.createTexture(probeDesc, noProbe);
        boundProbes_ = emptyProbes_.get();
        shadowPass_ = std::make_unique<ShadowPass>(device, target.framesInFlight());
        scenePass_ = std::make_unique<ScenePass>(device, assets, *frameLayout_, target.framesInFlight(), target.extent(), settings_);
        toneMap_ = std::make_unique<ToneMapPass>(device, target);
        useSceneImage();

        // One uniform buffer per frame in flight, so the CPU can write the next frame's data while the GPU
        // still reads the previous one.
        for (uint32_t i = 0; i < target.framesInFlight(); ++i) {
            FrameResources frame;
            frame.uniforms = device.createBuffer(
                    {sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
            const Rhi::BindGroupEntry entry{0, frame.uniforms.get(), nullptr};
            frame.uniformsGroup = device.createBindGroup(*uniformsLayout_, {&entry, 1});
            frames_.push_back(std::move(frame));
        }
        createFrameGroups();
    }

    void Renderer::setSettings(const RenderSettings& settings)
    {
        requireSamples(device_, settings.samples);
        settings_ = settings;
    }

    void Renderer::createFrameGroups()
    {
        for (FrameResources& frame : frames_) {
            const Rhi::Texture* specular = boundEnvironment_ != nullptr ? &boundEnvironment_->specularCube() : emptyCube_.get();
            const Rhi::Texture* sky = boundEnvironment_ != nullptr ? &boundEnvironment_->skyCube() : emptyCube_.get();
            const Rhi::BindGroupEntry entries[] = {{0, frame.uniforms.get(), nullptr}, {1, nullptr, &shadowPass_->map()}, {2, nullptr, specular}, {3, nullptr, sky}, {4, nullptr, boundAo_}, {5, nullptr, boundProbes_}, {6, nullptr, boundGi_}};
            frame.bindGroup = device_.createBindGroup(*frameLayout_, entries);
        }
    }

    void Renderer::adapt(const Environment* environment, const LightProbes::Baked* probes)
    {
        if (scenePass_->adapt(target_.extent(), settings_)) useSceneImage();
        // The light probes of the scene (or the empty pixel): the groups point to their texture.
        const Rhi::Texture* wantedProbes = probes != nullptr ? probes->texture.get() : emptyProbes_.get();
        const uint64_t wantedGeneration = probes != nullptr ? probes->generation : 0;
        if (wantedProbes != boundProbes_ || wantedGeneration != boundProbesGeneration_) {
            device_.waitIdle(); // frames in flight still read the old one through their groups
            boundProbes_ = wantedProbes;
            boundProbesGeneration_ = wantedGeneration;
            createFrameGroups();
        }
        if (shadowPass_->adapt(settings_.shadows)) createFrameGroups();
        // The depth image, which the passes that look at the picture read: made when something wants it, and again for a new size.
        if (settings_.ssao || settings_.ssr || settings_.dof || settings_.taa || settings_.motionBlur || settings_.ssgi) {
            if (!depth_) depth_ = std::make_unique<DepthPass>(device_, *uniformsLayout_);
            if (depth_->adapt(target_.extent(), settings_.taa || settings_.motionBlur || settings_.ssgi)) ssrIsForImages_ = dofIsForImages_ = taaIsForImages_ = motionBlurIsForImages_ = giIsForImages_ = false; // the depth image is a new one
        }
        // The ambient occlusion: its images are made when it is first on, and again for a new depth image; the groups point to them (or to the white pixel when it is off).
        bool aoChanged = false;
        if (settings_.ssao) {
            if (!ao_) ao_ = std::make_unique<AoPass>(device_);
            aoChanged = ao_->adapt(depth_->image());
        }
        const Rhi::Texture* wantedAo = settings_.ssao ? &ao_->result() : emptyAo_.get();
        if (aoChanged || wantedAo != boundAo_) {
            device_.waitIdle(); // frames in flight still read the old one through their groups
            boundAo_ = wantedAo;
            createFrameGroups();
        }
        // The global illumination: its images are made when it is first on, and again for a new size; the groups point to them (or to the black pixel when it is off).
        bool giChanged = false;
        if (settings_.ssgi) {
            if (!gi_) gi_ = std::make_unique<SsgiPass>(device_);
            giChanged = gi_->adapt(target_.extent());
            if (giChanged) giIsForImages_ = false;
        }
        const Rhi::Texture* wantedGi = settings_.ssgi ? &gi_->result() : emptyGi_.get();
        if (giChanged || wantedGi != boundGi_) {
            device_.waitIdle(); // frames in flight still read the old one through their groups
            boundGi_ = wantedGi;
            createFrameGroups();
        }
        if (environment != boundEnvironment_) {
            device_.waitIdle(); // frames in flight still read the cubes the groups point to
            boundEnvironment_ = environment;
            createFrameGroups();
        }
    }

    void Renderer::useSceneImage()
    {
        toneMap_->setSource(scenePass_->image());
        bloomIsForSceneImage_ = false; // the glow is made again from the new image, when it is next wanted
        ssrIsForImages_ = false;       // and so are the reflections
        dofIsForImages_ = false;       // and the blur
        motionBlurIsForImages_ = false;
        giIsForImages_ = false;        // and the light of the global illumination, which reads the picture
        taaIsForImages_ = false;       // and the blend of frames
    }

    const Rhi::RenderTexture& Renderer::colorImage() const
    {
        return colorIsTaa_ ? taa_->result() : scenePass_->image();
    }

    void Renderer::prepareTaa()
    {
        if (!taa_) taa_ = std::make_unique<TaaPass>(device_);
        if (taaIsForImages_) return;
        taa_->setSource(scenePass_->image(), depth_->image());
        colorIsTaa_ = true;
        scenePass_->particlePass().adaptOver(taa_->result().colorFormat()); // the particles are drawn over its result, tested against the depth image
        scenePass_->particlePass().bindDepth(depth_->image());
        toneMap_->setSource(taa_->result());
        bloomIsForSceneImage_ = ssrIsForImages_ = dofIsForImages_ = motionBlurIsForImages_ = giIsForImages_ = false; // they read the blend now
        taaIsForImages_ = true;
        hasPreviousViewProjection_ = false;
    }

    void Renderer::prepareBloom()
    {
        if (!bloom_) bloom_ = std::make_unique<BloomPass>(device_); // made when bloom is first asked for: a game that does not use it pays nothing
        if (bloomIsForSceneImage_) return;
        bloom_->setSource(colorImage());
        toneMap_->setBloom(bloom_->result());
        bloomIsForSceneImage_ = true;
    }

    void Renderer::prepareDepthOfField()
    {
        if (!dof_) dof_ = std::make_unique<DofPass>(device_);
        if (dofIsForImages_) return;
        dof_->setSource(colorImage(), depth_->image());
        if (!settings_.motionBlur) toneMap_->setBlurred(dof_->result()); // with motion blur, that is what the tone mapping reads
        dofIsForImages_ = true;
        motionBlurIsForImages_ = false; // it reads this
    }

    void Renderer::prepareGi()
    {
        if (giIsForImages_) return;
        gi_->setSource(colorImage(), depth_->image());
        giIsForImages_ = true;
        giRadianceReady_ = false; // the picture it reads has not been drawn since: the first frame is black
    }

    void Renderer::prepareMotionBlur()
    {
        if (!motionBlur_) motionBlur_ = std::make_unique<MotionBlurPass>(device_);
        if (motionBlurIsForImages_ && motionBlurReadsDof_ == settings_.dof) return;
        motionBlur_->setSource(settings_.dof ? dof_->result() : colorImage(), depth_->image());
        toneMap_->setBlurred(motionBlur_->result());
        motionBlurReadsDof_ = settings_.dof;
        motionBlurIsForImages_ = true;
    }

    void Renderer::prepareReflections()
    {
        if (!ssr_) ssr_ = std::make_unique<SsrPass>(device_);
        if (ssrIsForImages_) return;
        ssr_->setSource(colorImage(), depth_->image());
        toneMap_->setReflections(ssr_->result());
        ssrIsForImages_ = true;
    }

    Camera Renderer::cameraOf(const SceneImpl& scene) const
    {
        if (cameraOverride_ != nullptr) return *cameraOverride_;
        Camera camera;
        const EntityId cameraEntity = scene.activeCamera();
        if (scene.hasCamera(cameraEntity)) {
            const Transform transform = scene.worldTransform(cameraEntity); // in the world, under whatever the camera hangs from
            const CameraSettings settings = scene.camera(cameraEntity);
            camera.position = transform.position;
            camera.target = transform.position + transform.forward();
            camera.up = transform.up();
            camera.fovY = settings.fovY;
            camera.nearPlane = settings.nearPlane;
            camera.farPlane = settings.farPlane;
        }
        return camera;
    }

    void Renderer::updateUniforms(uint32_t frame, const Camera& camera, const FrameLights& lights, const ShadowSet* shadows, const Environment* environment, const Fog& fog, const LightProbes::Baked* probes, float probeIntensity)
    {
        const Rhi::Extent extent = target_.extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

        FrameUniforms uniforms{};
        uniforms.view = camera.view();
        const Mat4 plainProjection = camera.projection(aspect);
        // With temporal anti-aliasing every frame is drawn a fraction of a pixel to one side, a different one each time (the first, which has nothing to blend with, is not).
        const bool shifted = settings_.taa && hasPreviousViewProjection_;
        const Vec2 shift = shifted ? taaJitter(taaFrame_) : Vec2{0.0f, 0.0f};
        uniforms.projection = shifted ? jitteredProjection(plainProjection, shift, extent.width, extent.height) : plainProjection;
        // Where things were last frame (this frame's place for a camera that has no last frame), and the shift in clip space, for the velocity image.
        uniforms.previousViewProjection = hasPreviousViewProjection_ ? previousViewProjection_ : plainProjection * camera.view();
        uniforms.motionParams = {shift.x * 2.0f / static_cast<float>(extent.width), shift.y * 2.0f / static_cast<float>(extent.height), 0.0f, 0.0f};
        uniforms.lightDirection = lights.lightDirection;
        uniforms.lightColor = lights.lightColor;
        uniforms.ambient = lights.ambient;
        uniforms.pointLightCount = lights.pointLightCount;
        uniforms.screenWidth = extent.width;
        uniforms.screenHeight = extent.height;
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            uniforms.pointLights[i] = lights.pointLights[i];
        }
        // How busy the tiles are is worked out only while someone reads it (its topic is on).
        const bool tellTiles = lightTopics_ && lightTopics_->tileMostWanted->on();
        LightTileStats tileStats;
        buildLightTiles(lights, uniforms.view, plainProjection, camera.nearPlane, settings_.lightCulling, uniforms.lightTiles, tellTiles ? &tileStats : nullptr);
        if (tellTiles) recordLightTiles(*lightTopics_, tileStats);
        if (shadows != nullptr) {
            // y: how wide the light is, as the tangent of half the sun's size in the sky (a point on a surface sees the sun as a disc this wide, so the shadow edge is this much wider for each metre between the
            // thing and the surface)
            uniforms.shadowParams = {static_cast<float>(shadows->count), std::tan(Angle::degrees(settings_.shadowSoftness * 0.5f).radians()), 0.0f, 0.0f};
            for (uint32_t i = 0; i < shadows->count; ++i) {
                const ShadowCascade& cascade = shadows->cascades[i];
                uniforms.lightViewProjection[i] = cascade.viewProjection;
                uniforms.cascadeSplits[i] = cascade.splitFar;
                uniforms.cascadeBlendStart[i] = cascade.blendStart;
                uniforms.cascadeParams[i] = {cascade.depthBias, cascade.normalOffset, cascade.uvTexel, cascade.depthRange};
                uniforms.cascadeAtlas[i] = {cascade.uvOffsetX, cascade.uvOffsetY, cascade.uvScale, cascade.texelWorldSize};
            }
        }
        uniforms.fogColor = {fog.color.r, fog.color.g, fog.color.b, 0.0f};
        uniforms.fogParams = {fog.density, fog.start, fog.heightFalloff, 0.0f};
        if (probes != nullptr && probeIntensity > 0.0f) {
            const LightProbeVolume& volume = probes->volume;
            uniforms.probeMin = {probes->center.x - volume.size.x * 0.5f, probes->center.y - volume.size.y * 0.5f, probes->center.z - volume.size.z * 0.5f, probeIntensity};
            uniforms.probeSize = {volume.size.x, volume.size.y, volume.size.z, 0.0f};
            uniforms.probeCounts = {static_cast<float>(volume.countX), static_cast<float>(volume.countY), static_cast<float>(volume.countZ), 1.0f};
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
    }

    void Renderer::setTelemetry(Telemetry& core, ThumbnailRing& thumbnails)
    {
        lightTopics_ = registerLightTopics(core);
        sceneTopics_ = registerSceneTopics(core);
        telemetry_ = &core;
        thumbnails_ = &thumbnails;
        thumbnailTopic_ = &core.topics().add({thumbnailTopicName, SignalKind::Metric, "render", TelemetryMode::Watch, false, std::nullopt, "", "Picture brightness (thumbnail)"});
    }

    void Renderer::keepThumbnail()
    {
        if (!thumbnailPass_) return;
        // The thumbnail of a frame that finished since is read now, when the target gives its slot out again: the GPU is done with it, and nothing waits.
        const std::optional<uint64_t> taken = thumbnailPass_->collect(target_.frameIndex(), thumbnailScratch_);
        if (!taken || !thumbnailTopic_->on()) return;
        thumbnails_->add(*taken, thumbnailScratch_);
        LENS_METRIC(*thumbnailTopic_, thumbnailMeanLuma(thumbnailScratch_));
    }

    void Renderer::recordThumbnail(Rhi::CommandList& commandList)
    {
        if (!thumbnailPass_) thumbnailPass_ = std::make_unique<ThumbnailPass>(device_, toneMap_->layout(), target_.framesInFlight());
        const bool blurred = settings_.dof || settings_.motionBlur;
        thumbnailPass_->record(commandList, toneMap_->sceneBindings(blurred), settings_.hdr ? settings_.exposureStops : 0.0f, settings_.hdr ? settings_.toneMapper : ToneMapper::Linear, target_.frameIndex(), telemetry_->store().currentFrame().frame());
    }

    RenderStats Renderer::drawFrame(const SceneImpl& scene, const OverlayFrame* overlay, const std::vector<DebugVertex>* debugLines, const CanvasFrame* canvas, const ParticleSystem* particles)
    {
        using Clock = std::chrono::steady_clock;
        const auto milliseconds = [](Clock::time_point from, Clock::time_point to) {
            return std::chrono::duration<double, std::milli>(to - from).count();
        };

        RenderStats stats;
        const auto start = Clock::now();
        Rhi::CommandList* commandList;
        {
            LENS_PROFILE(profiler_, "Acquire image");
            commandList = target_.beginFrame();
        }
        const auto acquired = Clock::now();
        stats.acquireMs = milliseconds(start, acquired);
        if (commandList == nullptr) {
            return stats; // minimized or being resized: skip this frame
        }
        ++frameNumber_;
        if (thumbnails_ != nullptr) {
            LENS_PROFILE(profiler_, "Thumbnail: collect");
            keepThumbnail();
        }

        Environment* environment = settings_.environmentLighting ? assets_.environment(scene.environment()) : nullptr;
        const LightProbes::Baked* baked = probes_ != nullptr ? probes_->active(scene) : nullptr;
        {
            LENS_PROFILE(profiler_, "Adapt");
            adapt(environment, baked);
        }
        const uint32_t frame = target_.frameIndex();
        const Camera camera = cameraOf(scene);
        FrameLights lights;
        {
            LENS_PROFILE(profiler_, "Gather lights");
            lights = gatherLights(scene, camera.position, lightScratch_);
            if (lightTopics_) recordLightSelection(*lightTopics_, lightScratch_, lights.pointLightCount);
        }

        // What the camera sees, from the same matrices the shaders get: it decides what is drawn, and which shadows can reach what is seen.
        const float aspect = static_cast<float>(target_.extent().width) / static_cast<float>(target_.extent().height);
        const Frustum frustum(camera.projection(aspect) * camera.view());
        const float ppm = pixelsPerMetre(camera.fovY.radians(), static_cast<float>(target_.extent().height));
        {
            LENS_PROFILE(profiler_, "Prepare shadows");
            ShadowView shadowView;
            shadowView.camera = {camera.view(), std::tan(camera.fovY.radians() * 0.5f), aspect, camera.nearPlane, camera.farPlane};
            shadowView.cascades = settings_.shadowCascades;
            shadowView.distance = settings_.shadowDistance;
            shadowView.cull = settings_.culling;
            shadowView.lod = {camera.position, ppm, settings_.lodPixelError * shadowLodTolerance};
            shadowPass_->prepare(settings_.shadows, shadowView, scene, assets_, lights);
        }
        {
            LENS_PROFILE(profiler_, "Update uniforms");
            updateUniforms(frame, camera, lights, shadowPass_->shadows(), environment, scene.fog(), baked, baked != nullptr ? LightProbes::intensityOf(scene, probes_->activeEntity(scene)) : 0.0f);
        }

        // Named regions: capture tools show them, and the GPU time of each is measured. "Frame" is all of it.
        commandList->beginRegion("Frame");

        // The cubes of the environment are drawn once; the empty cube (bound when there is no environment) is cleared once.
        if (emptyAoNeedsClear_) {
            commandList->beginRendering(*emptyAo_, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
            commandList->endRendering();
            emptyAoNeedsClear_ = false;
        }
        if (emptyGiNeedsClear_) {
            commandList->beginRendering(*emptyGi_, {{0.0f, 0.0f, 0.0f, 0.0f}, 1.0f}); // no light, and no ray met anything: the probes are not reduced
            commandList->endRendering();
            emptyGiNeedsClear_ = false;
        }
        if (emptyCubeNeedsClear_) {
            environmentBuilder_->clear(*emptyCube_, *commandList);
            emptyCubeNeedsClear_ = false;
        }
        if (environment != nullptr) {
            LENS_PROFILE(profiler_, "Record environment");
            environmentBuilder_->build(*environment, *commandList);
        }

        PassCount shadowsDrawn;
        {
            LENS_PROFILE(profiler_, "Record shadows");
            shadowsDrawn = shadowPass_->record(*commandList, settings_.shadows, frame, settings_.instancing);
        }
        const auto countPass = [&](const char* name, const PassCount& count) {
            stats.passes[stats.passCount++] = {name, count};
        };
        if (shadowsDrawn.drawCalls > 0) countPass("Shadows", shadowsDrawn);

        // The particles of the frame, as instances in one list (the farthest first for the ones that blend by alpha).
        ParticleDraw particleDraw;
        if (particles != nullptr) {
            LENS_PROFILE(profiler_, "Collect particles");
            particles->collect(camera.position, particleInstances_, particleBatches_);
            particleDraw = {particleInstances_, particleBatches_};
        }

        const bool depthNeeded = settings_.ssao || settings_.ssr || settings_.dof || settings_.taa || settings_.motionBlur || settings_.ssgi;
        const ScenePass::Frame sceneFrame{frame, *frames_[frame].bindGroup, camera.position, environment != nullptr, settings_.culling ? &frustum : nullptr, settings_.instancing, debugLines, settings_.taa ? nullptr : &particleDraw, frameNumber_, settings_.taa || settings_.motionBlur || settings_.ssgi, LodView{camera.position, ppm, settings_.lodPixelError}, sceneTopics_ ? &*sceneTopics_ : nullptr};
        PassCount depthDrawn;
        if (depthNeeded) {
            LENS_PROFILE(profiler_, "Record depth");
            scenePass_->prepare(scene, sceneFrame);
            depthDrawn = depth_->record(*commandList, *scenePass_, *frames_[frame].uniformsGroup);
        }
        if (settings_.ssao) {
            LENS_PROFILE(profiler_, "Record occlusion");
            const Mat4 projection = camera.projection(aspect);
            ao_->record(*commandList, {projection[0][0], projection[1][1], settings_.ssaoRadius, settings_.ssaoIntensity});
        }
        // The global illumination: rays through the depth image, taking the light of what they meet from the picture of the last frame. Before the scene, which reads it.
        if (settings_.ssgi) {
            LENS_PROFILE(profiler_, "Record global illumination");
            prepareGi();
            const Mat4 projection = camera.projection(aspect);
            gi_->record(*commandList, {reprojection(hasPreviousViewProjection_ ? previousViewProjection_ : projection * camera.view(), camera.view()), projection[0][0], projection[1][1], settings_.ssgiRadius,
                                       settings_.ssgiIntensity, 0.9f, static_cast<uint32_t>(frameNumber_), giRadianceReady_});
        }
        ScenePass::Drawn drawn;
        {
            LENS_PROFILE(profiler_, "Record scene");
            drawn = scenePass_->record(*commandList, scene, sceneFrame);
        }
        stats.drawCalls = drawn.drawCalls;
        stats.triangles = drawn.triangles;
        if (depthDrawn.drawCalls > 0) countPass(settings_.ssao ? "Occlusion" : "Depth", depthDrawn); // the depth pass, which is the occlusion's first step
        countPass("Scene", drawn);
        if (scenePass_->particlesDrawn().drawCalls > 0) countPass("Particles", scenePass_->particlesDrawn());

        // Temporal anti-aliasing: this frame blended with the ones before, where the picture was last frame. Everything after reads the result.
        if (settings_.taa) {
            LENS_PROFILE(profiler_, "Record temporal anti-aliasing");
            prepareTaa();
            const Mat4 projection = camera.projection(aspect);
            if (!hasPreviousViewProjection_) taa_->forgetHistory();
            taa_->record(*commandList, {reprojection(hasPreviousViewProjection_ ? previousViewProjection_ : projection * camera.view(), camera.view()), projection[0][0], projection[1][1], settings_.taaHistory});
            // The particles are not in the scene image, whose blend would smear them (they have no velocity): they are drawn over the result, after the history is kept, tested against the depth image.
            if (!particleDraw.batches.empty()) {
                LENS_PROFILE(profiler_, "Record particles");
                commandList->beginRegion("Particles");
                taa_->beginOver(*commandList);
                const PassCount particlesDrawn = scenePass_->particlePass().recordOver(*commandList, frame, *frames_[frame].bindGroup, particleDraw);
                taa_->endOver(*commandList);
                commandList->endRegion();
                if (particlesDrawn.drawCalls > 0) countPass("Particles", particlesDrawn);
            }
            taaFrame_ = (taaFrame_ + 1) % taaSequenceLength;
        } else if (colorIsTaa_) {
            // Turned off: the passes after the scene read the scene image again.
            colorIsTaa_ = false;
            useSceneImage();
        }

        if (!settings_.motionBlur && motionBlurWasOn_) {
            motionBlurWasOn_ = false;
            dofIsForImages_ = false; // the tone mapping reads the depth of field's image again (made again, which binds it)
        }

        // The depth of field: the scene image blurred by the distance of each pixel from the focus. The reflections and the glow are added to it after, by the tone mapping.
        if (settings_.dof) {
            LENS_PROFILE(profiler_, "Record depth of field");
            prepareDepthOfField();
            dof_->record(*commandList, {settings_.dofFocusDistance, settings_.dofAperture, settings_.dofMaxBlur}, target_.extent().height);
        }

        // Motion blur: the picture so far (with the depth of field, if it is on) smeared along the camera's movement since the last frame.
        if (settings_.motionBlur) {
            LENS_PROFILE(profiler_, "Record motion blur");
            prepareMotionBlur();
            const Mat4 projection = camera.projection(aspect);
            motionBlur_->record(*commandList, {reprojection(hasPreviousViewProjection_ ? previousViewProjection_ : projection * camera.view(), camera.view()), projection[0][0], projection[1][1], settings_.motionBlurStrength, 24.0f});
            motionBlurWasOn_ = true;
        }
        // Where the camera was, for the passes that follow it (temporal anti-aliasing, motion blur): this frame's, kept for the next.
        if (settings_.taa || settings_.motionBlur || settings_.ssgi) {
            previousViewProjection_ = camera.projection(aspect) * camera.view();
            hasPreviousViewProjection_ = true;
        } else {
            hasPreviousViewProjection_ = false;
        }

        // The reflections of the picture in itself, from the scene image and the depth image: light that the tone mapping adds.
        if (settings_.ssr) {
            LENS_PROFILE(profiler_, "Record reflections");
            prepareReflections();
            const Mat4 projection = camera.projection(aspect);
            ssr_->record(*commandList, {projection[0][0], projection[1][1], settings_.ssrDistance, settings_.ssrIntensity});
        }

        // The glow of what is brighter than white, from the scene image, into small images of its own. Needs light above 1 to take: without HDR there is none.
        const bool bloomOn = settings_.bloom && settings_.hdr && settings_.bloomIntensity > 0.0f;
        if (bloomOn) {
            LENS_PROFILE(profiler_, "Record bloom");
            prepareBloom();
            bloom_->record(*commandList);
        }

        if (thumbnailTopic_ != nullptr && thumbnailTopic_->on()) {
            LENS_PROFILE(profiler_, "Record thumbnail");
            recordThumbnail(*commandList);
        }

        // The picture: the scene image through the exposure and the tone curve, into the target.
        {
            LENS_PROFILE(profiler_, "Record tone mapping");
            commandList->beginRegion("Tone mapping");
            commandList->beginRendering({backgroundColor, 1.0f}); // the triangle covers all of it; the null backend, which draws nothing, shows this colour
            // Without HDR the scene image is 8 bits: whatever is above 1 is already gone, so there is nothing for a curve or an exposure to work on.
            toneMap_->draw(*commandList, settings_.hdr ? settings_.exposureStops : 0.0f, settings_.hdr ? settings_.toneMapper : ToneMapper::Linear, bloomOn ? settings_.bloomIntensity : 0.0f, settings_.ssr, settings_.dof || settings_.motionBlur, settings_.grade);
            commandList->endRegion();
            countPass("Tone mapping", {1, 1, 0, 0}); // one triangle that covers the screen
        }
        if (settings_.ssgi) giRadianceReady_ = true; // the picture it takes light from (the scene's, or the temporal anti-aliasing's) has been drawn now

        // The canvas and the overlay go last, so they are on top of everything, and are not tone mapped. The canvas is under the overlay.
        const bool drawCanvas = canvas != nullptr && canvas->canvas != nullptr && !canvas->canvas->items().empty();
        const bool drawOverlay = overlay != nullptr && overlay->collector != nullptr && overlay->info != nullptr;
        if (drawCanvas || drawOverlay) {
            LENS_PROFILE(profiler_, "Record canvas and overlay");
            if (!overlay_) overlay_ = std::make_unique<OverlayRenderer>(device_, target_);
            FontBank& bank = assets_.fontBank();

            // Every font and size the frame uses goes into the atlas first (it may be made again, which waits for the GPU), then everything is laid out.
            std::vector<const OverlayFont*>& fonts = fontScratch_; // kept from frame to frame: a list made again each frame is an allocation each time it grows
            fonts.clear();
            const OverlayFont* overlayFont = nullptr;
            if (drawOverlay) {
                overlayFont = &bank.font(FontFace::builtIn(), overlayFontHeight(overlay->contentScale, overlay->overlayScale));
                fonts.push_back(overlayFont);
            }
            if (drawCanvas) {
                addCanvasFonts(canvas->canvas->items(), canvas->pixelsPerUnit, bank, fonts);
            }
            overlay_->prepare(fonts);

            overlayBuilder_.clear();
            if (drawCanvas) {
                buildCanvas(overlayBuilder_, canvas->canvas->items(), canvas->pixelsPerUnit, bank, [&](const OverlayFont& font) { return overlay_->sheet(font); });
                overlayBuilder_.truncate(OverlayRenderer::maxQuads - overlayReserve); // what the overlay needs is never taken by the canvas
            }
            if (drawOverlay) {
                if (const GlyphSheet sheet = overlay_->sheet(*overlayFont); sheet.font != nullptr) {
                    buildOverlay(overlayBuilder_, *overlay->collector, *overlay->info, sheet, overlay->view);
                }
            }
            commandList->beginRegion("Overlay");
            overlay_->draw(*commandList, frame, target_.extent(), overlayBuilder_);
            commandList->endRegion();
        }

        commandList->endRendering();
        commandList->endRegion(); // Frame
        const auto recorded = Clock::now();
        stats.recordMs = milliseconds(acquired, recorded);
        {
            LENS_PROFILE(profiler_, "Present");
            target_.endFrame();
        }
        stats.presentMs = milliseconds(recorded, Clock::now());
        return stats;
    }

} // Lens::Internal
