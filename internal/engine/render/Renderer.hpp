#pragma once

#include <array>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include <optional>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/screenspace/AoPass.hpp"
#include "engine/passes/DepthPass.hpp"
#include "engine/screenspace/SsgiPass.hpp"
#include "engine/post/BloomPass.hpp"
#include "engine/frame/CameraMath.hpp"
#include "engine/post/DofPass.hpp"
#include "engine/post/MotionBlurPass.hpp"
#include "engine/post/TaaPass.hpp"
#include "engine/canvas/CanvasImpl.hpp"
#include "engine/passes/DebugRenderer.hpp"
#include "engine/environment/Environment.hpp"
#include "engine/environment/EnvironmentBuilder.hpp"
#include "engine/frame/FrameUniforms.hpp"
#include "engine/lighting/LightProbes.hpp"
#include "engine/materials/MaterialUniforms.hpp"
#include "engine/frame/RenderSettings.hpp"
#include "engine/passes/ScenePass.hpp"
#include "engine/screenspace/SsrPass.hpp"
#include "engine/lighting/Lights.hpp"
#include "engine/lighting/LightRecords.hpp"
#include "engine/overlay/OverlayContent.hpp"
#include "engine/overlay/OverlayRenderer.hpp"
#include "engine/scene/ParticleSystem.hpp"
#include "engine/frame/PassCount.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/geometry/ShadowMath.hpp"
#include "engine/passes/ShadowPass.hpp"
#include "engine/post/ThumbnailPass.hpp"
#include "engine/post/ToneMapPass.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "engine/frame/ToneMapping.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What drawing one frame cost and produced.
    struct RenderStats {
        uint32_t drawCalls{0}; // of the Scene pass
        uint64_t triangles{0};
        // What each pass drew, in the order they ran. The passes that did not run (shadows off, nothing to draw) are not in it.
        struct Pass {
            const char* name{""};
            PassCount count;
        };
        static constexpr size_t maxPasses = 8; // shadows, occlusion, scene, particles, tone mapping: five at most today
        std::array<Pass, maxPasses> passes{};
        size_t passCount{0};
        double acquireMs{0.0}; // waiting for the GPU and for a free image
        double recordMs{0.0};  // preparing and recording the commands
        double presentMs{0.0}; // submitting and showing the frame (vsync waits here)
    };

    // What the overlay needs to draw itself: the statistics and some words. Pass nullptr to drawFrame for no overlay.
    struct OverlayFrame {
        const StatsCollector* collector{nullptr};
        const OverlayInfo* info{nullptr};
        float contentScale{1.0f}; // pixels per screen unit of the window (2 on a Retina screen); 1 for pictures without a window
        float overlayScale{1.0f}; // the user's size setting
        OverlayView view{};       // which page, and the profiler it reads
    };

    // The game's canvas for a frame: what was drawn, and how many pixels one screen unit is on the picture it is drawn on (the pixel density of the window's
    // screen; for a picture of another size, the scale that fits the canvas in it). Pass nullptr to drawFrame for no canvas.
    struct CanvasFrame {
        const CanvasImpl* canvas{nullptr};
        float pixelsPerUnit{1.0f};
    };

    // Draws a scene into a render target: every entity with a Transform and a MeshRenderer, seen through the
    // scene's active camera and lit by its directional light. It only knows the rhi interface, never a graphics API.
    //
    // A frame is a list of passes, in this order:
    //   Environment   (once for each environment a scene uses, the first frame that has it) the sky and its blurred copies, into cube textures
    //   Shadows       (when they are on) the meshes that cast shadows, seen from the sun, into a depth texture: the shadow map
    //   Scene         the meshes and the debug lines, drawn in HDR (16-bit floats, so light brighter than 1 is kept) into a render texture of the
    //                 size of the target, anti-aliased with the renderer's sample count
    //   Tone mapping  that image read, with the exposure and a tone curve, into the target
    //   Overlay       the game's canvas (text, rectangles), then the developer overlay on top of it, in the target's own (8-bit) colours, so it is never tone mapped
    // The renderer owns the anti-aliasing (the targets only present), and makes the scene image again when the target changes size.
    class Renderer final : public RenderSettingsSink, Immovable {
    public:
        // The device, target and assets must outlive the renderer. The settings: see RenderSettings; the sample count must be one the device supports (see
        // Device::sampleCounts), or this throws.
        Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets, const RenderSettings& settings = {});

        // Changes how the renderer draws, as a whole. Takes effect at the start of the next frame: the scene image, the pipelines and the shadow map are made
        // again then, if the new settings need it. Throws, and changes nothing, for a sample count the device does not support.
        void setSettings(const RenderSettings& settings) override;
        [[nodiscard]] const RenderSettings& settings() const noexcept { return settings_; }

        // The baked light probes to light the scene with (see LightProbes), or null for none. Not owned; it must outlive the renderer.
        void setLightProbes(const LightProbes* probes) noexcept { probes_ = probes; }

        // Draws the scene from this camera instead of the scene's active one (a picture for a light probe, for example), or from the scene's own when null. Not owned.
        void setCameraOverride(const Camera* camera) noexcept { cameraOverride_ = camera; }
        // The camera of the inspection session, when a tool has chosen one (see camera.set): drawn from instead of the scene's, unless an override is set. The renderer reads it every frame; null for none.
        void setSessionCamera(const std::optional<Camera>* camera) noexcept { sessionCamera_ = camera; }

        // The image the scene was drawn into (HDR, before the tone mapping): readable once a frame has been drawn.
        [[nodiscard]] const Rhi::RenderTexture& sceneImage() const noexcept { return scenePass_->image(); }

        // Where the parts of a frame time themselves (see Profiler). Optional, and not owned; null for none.
        void setProfiler(Profiler* profiler) noexcept { profiler_ = profiler; }

        // Where the renderer's choices (the lights, the levels of detail, what is in view) are told as records (docs/telemetry.md). Optional; the topics are made in `core`, which must outlive the renderer.
        // `thumbnails` is where the frame thumbnails are kept while the topic `frame.thumbnail` is on (Watch): it must outlive the renderer too.
        void setTelemetry(Telemetry& core, ThumbnailRing& thumbnails);

        // Draws and presents one frame. Does nothing (and returns only the waiting time) if the target cannot be drawn to
        // right now.
        // With an overlay frame, the developer overlay is drawn over the scene; with debug lines, those are drawn into the scene (before the
        // overlay); with a canvas, its text and rectangles are drawn over the scene and under the overlay. None of them is counted in the statistics.
        RenderStats drawFrame(const SceneImpl& scene, const OverlayFrame* overlay = nullptr, const std::vector<DebugVertex>* debugLines = nullptr,
                              const CanvasFrame* canvas = nullptr, const ParticleSystem* particles = nullptr);

    private:
        // What each frame in flight owns: its uniform buffer and the bind group that points to it.
        struct FrameResources {
            std::unique_ptr<Rhi::Buffer> uniforms;
            std::unique_ptr<Rhi::BindGroup> bindGroup;
            std::unique_ptr<Rhi::BindGroup> uniformsGroup; // the uniforms alone: what the depth and normals pass of the ambient occlusion binds (the frame's own group holds the occlusion it makes)
        };

        // The camera of the scene (its active camera entity, or a default viewpoint when there is none).
        [[nodiscard]] Camera cameraOf(const SceneImpl& scene) const;
        // Writes the frame's uniforms. `shadow` is what the sun's shadow map was fitted with, or null when nothing is in shadow.
        void updateUniforms(uint32_t frame, const Camera& camera, const FrameLights& lights, const ShadowSet* shadows, const Environment* environment, const Fog& fog, const LightProbes::Baked* probes, float probeIntensity);
        // The groups of the frames: the uniforms, the shadow map and the two cubes of `boundEnvironment_` (or an empty cube when it is null).
        void createFrameGroups();
        // Makes what depends on the target's size, the settings or the scene's environment again, if it changed. Waits for the GPU when it does, because
        // frames in flight still use the old ones. After the target's beginFrame: the target may have been rebuilt for a new window size.
        void adapt(const Environment* environment, const LightProbes::Baked* probes);
        // The scene image is new (or the first): what reads it, the bloom and the tone mapping, reads that one.
        void useSceneImage();
        // The frame thumbnail: reads the one whose frame has finished (in the frame's slot) into the ring, and records the pass that makes this frame's.
        void keepThumbnail();
        void recordThumbnail(Rhi::CommandList& commandList);
        // Makes the bloom pass if there is none, and the images of its chain for the scene image if they are not made yet, and tells the tone mapping where the glow is. Called when bloom is on.
        void prepareBloom();
        // The same for the reflections: the pass, its image for the scene image and the depth image, and where the tone mapping finds them.
        void prepareReflections();
        // The same for the depth of field.
        void prepareDepthOfField();
        void prepareTaa();
        void prepareMotionBlur();
        void prepareGi();
        // What the passes after the scene read as the scene: the blend of frames when temporal anti-aliasing is on, else the scene image itself.
        [[nodiscard]] const Rhi::RenderTexture& colorImage() const;

        Rhi::Device& device_;
        Rhi::RenderTarget& target_;
        const AssetsImpl& assets_;
        Profiler* profiler_{nullptr}; // not owned
        RenderSettings settings_;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout_; // set 0: per-frame uniforms, the shadow map and the cubes of the environment
        std::vector<FrameResources> frames_;
        // The passes, in the order they are recorded (the environment's cubes first, the overlay last).
        std::unique_ptr<EnvironmentBuilder> environmentBuilder_;
        std::unique_ptr<ShadowPass> shadowPass_;
        std::unique_ptr<ScenePass> scenePass_;
        std::unique_ptr<Rhi::BindGroupLayout> uniformsLayout_; // set 0 of the depth and normals pass: the uniforms
        std::unique_ptr<DepthPass> depth_;                     // made the first time something wants the depth image
        std::unique_ptr<AoPass> ao_;                           // made the first time ambient occlusion is on
        std::unique_ptr<Rhi::RenderTexture> emptyAo_;          // one pixel, white: what the scene reads when there is no ambient occlusion
        bool emptyAoNeedsClear_{true};
        const Rhi::Texture* boundAo_{nullptr};                 // the occlusion the frame groups point to
        const LightProbes* probes_{nullptr};                   // the baked light probes (not owned)
        const std::optional<Camera>* sessionCamera_{nullptr};  // not owned
        const Camera* cameraOverride_{nullptr};                // a camera to draw from instead of the scene's (not owned)
        std::unique_ptr<SsgiPass> gi_;                         // made the first time global illumination is on
        std::unique_ptr<Rhi::RenderTexture> emptyGi_;          // one pixel, black: what the scene reads when there is no global illumination
        bool emptyGiNeedsClear_{true};
        const Rhi::Texture* boundGi_{nullptr};                 // the light the frame groups point to
        bool giIsForImages_{false};                            // its source images (the last frame's picture and the depth image) are the current ones
        bool giRadianceReady_{false};                          // the picture it takes light from has been drawn
        std::unique_ptr<Rhi::Texture> emptyProbes_;            // one pixel: what the scene reads when no probes are baked
        uint64_t boundProbesGeneration_{0};                    // the generation of those (0 for the empty pixel)
        const Rhi::Texture* boundProbes_{nullptr};             // the probes the frame groups point to
        std::unique_ptr<MotionBlurPass> motionBlur_;           // made the first time motion blur is on
        bool motionBlurIsForImages_{false};
        bool motionBlurReadsDof_{false};                       // what it was made to read: the depth of field's image (else the scene's)
        bool motionBlurWasOn_{false};
        std::unique_ptr<TaaPass> taa_;                         // made the first time temporal anti-aliasing is on
        bool taaIsForImages_{false};
        bool colorIsTaa_{false};                               // the passes after the scene read the TAA result
        Mat4 previousViewProjection_;                          // last frame's, without the shift
        bool hasPreviousViewProjection_{false};
        uint64_t frameNumber_{0};                              // frames drawn, counting this one from 1
        uint32_t taaFrame_{0};                                 // which shift of the sequence this frame has
        std::unique_ptr<DofPass> dof_;                         // made the first time depth of field is on
        bool dofIsForImages_{false};
        std::unique_ptr<SsrPass> ssr_;                         // made the first time reflections are on
        bool ssrIsForImages_{false};                           // its source images (the scene's and the depth image) are the current ones
        std::unique_ptr<BloomPass> bloom_; // made the first time bloom is on
        bool bloomIsForSceneImage_{false};
        std::unique_ptr<ToneMapPass> toneMap_;
        std::unique_ptr<OverlayRenderer> overlay_; // made the first time an overlay is drawn
        OverlayBuilder overlayBuilder_;
        std::vector<const OverlayFont*> fontScratch_; // the fonts of the frame's canvas and overlay, for the same reason
        std::vector<ParticleInstance> particleInstances_; // the particles of the frame, ready to draw: kept from one frame to the next so that collecting them allocates nothing
        std::vector<ParticleSystem::Batch> particleBatches_;
        std::optional<LightTopics> lightTopics_;   // set with setTelemetry
        std::optional<SceneTopics> sceneTopics_;
        Telemetry* telemetry_{nullptr};            // set with setTelemetry, as is what follows
        ThumbnailRing* thumbnails_{nullptr};
        Topic* thumbnailTopic_{nullptr};           // the frame thumbnail is made and kept while it is on
        std::unique_ptr<ThumbnailPass> thumbnailPass_; // made when the thumbnail is first wanted
        std::vector<uint8_t> thumbnailScratch_{std::vector<uint8_t>(thumbnailBytes)};
        std::vector<LightCandidate> lightScratch_; // the lights that may be the nearest, kept from one frame to the next so that gathering them allocates nothing
        // The scene's environment: the cubes bound in the frame groups (an empty one without).
        std::unique_ptr<Rhi::RenderTexture> emptyCube_;  // one pixel, black, per face
        bool emptyCubeNeedsClear_{true};
        const Environment* boundEnvironment_{nullptr};
    };

} // Lens::Internal
