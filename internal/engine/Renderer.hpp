#pragma once

#include <lens/core/Immovable.hpp>
#include "util/Log.hpp"
#include <lens/core/Math.hpp>
#include <memory>
#include <vector>
#include "engine/AssetsImpl.hpp"
#include "engine/CameraMath.hpp"
#include "engine/DebugRenderer.hpp"
#include "engine/Environment.hpp"
#include "engine/EnvironmentBuilder.hpp"
#include "engine/FrameUniforms.hpp"
#include "engine/MaterialUniforms.hpp"
#include "engine/Lights.hpp"
#include "engine/OverlayContent.hpp"
#include "engine/OverlayRenderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/ShadowMath.hpp"
#include "engine/ToneMapPass.hpp"
#include "engine/ToneMapping.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Data that changes per object, sent with the draw call. Must match `Push` in mesh.vert.
    struct MeshPushConstants {
        Mat4 model;
    };

    // What drawing one frame cost and produced.
    struct RenderStats {
        uint32_t drawCalls{0};
        uint64_t triangles{0};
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
    //   Overlay       the developer overlay, on top, in the target's own (8-bit) colours, so it is never tone mapped
    // The renderer owns the anti-aliasing (the targets only present), and makes the scene image again when the target changes size.
    class Renderer : Immovable {
    public:
        // The device, target and assets must outlive the renderer. `samples` is the anti-aliasing: 1, 2, 4 or 8 samples per pixel (the device
        // must support it, see Device::sampleCounts).
        Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets, uint32_t samples = 1);

        // The anti-aliasing of the scene. Takes effect at the start of the next frame. Throws for a count the device does not support.
        void setSamples(uint32_t samples);
        [[nodiscard]] uint32_t samples() const noexcept { return samples_; }

        // How the HDR image is turned into the picture (see ToneMapping.hpp). The exposure is in stops: +1 doubles the light.
        void setExposure(float stops) noexcept { exposureStops_ = stops; }
        void setToneMapper(ToneMapper mapper) noexcept { toneMapper_ = mapper; }
        // HDR or not. Off, the scene is drawn into an 8-bit image, and the exposure and the tone mapper have no effect (the light is already cut off
        // at 1 by then). Takes effect at the start of the next frame.
        void setHdr(bool hdr) noexcept { hdr_ = hdr; }
        [[nodiscard]] bool hdr() const noexcept { return hdr_; }
        // How good the shadows of the sun are (Off: none, and no pass for them). Takes effect at the start of the next frame.
        void setShadowQuality(ShadowQuality quality) noexcept { shadowQuality_ = quality; }
        [[nodiscard]] ShadowQuality shadowQuality() const noexcept { return shadowQuality_; }
        // Whether the scene's environment, if it has one, lights things and is the background. Off, it is ignored as if the scene had none (the
        // ambient colour of its light lights things, and the background is a plain colour). Takes effect at the start of the next frame.
        void setEnvironmentLighting(bool on) noexcept { environmentLighting_ = on; }
        [[nodiscard]] bool environmentLighting() const noexcept { return environmentLighting_; }
        [[nodiscard]] float exposure() const noexcept { return exposureStops_; }
        [[nodiscard]] ToneMapper toneMapper() const noexcept { return toneMapper_; }

        // Draws and presents one frame. Does nothing (and returns only the waiting time) if the target cannot be drawn to
        // right now.
        // With an overlay frame, the developer overlay is drawn over the scene; with debug lines, those are drawn into the scene (before the
        // overlay). Neither is counted in the statistics.
        RenderStats drawFrame(const SceneImpl& scene, const OverlayFrame* overlay = nullptr, const std::vector<DebugVertex>* debugLines = nullptr);

    private:
        // What each frame in flight owns: its uniform buffer and the bind group that points to it.
        struct FrameResources {
            std::unique_ptr<Rhi::Buffer> uniforms;
            std::unique_ptr<Rhi::BindGroup> bindGroup;
        };

        // What the shadow pass needs per object: the light's view and projection times the object's model matrix. Must match `Push` in shadow.vert.
        struct ShadowPush {
            Mat4 lightModel;
        };

        // The camera of the scene (its active camera entity, or a default viewpoint when there is none).
        [[nodiscard]] Camera cameraOf(const SceneImpl& scene) const;
        // Writes the frame's uniforms. `shadow` is what the sun's shadow map was fitted with, or null when nothing is in shadow.
        void updateUniforms(uint32_t frame, const Camera& camera, const FrameLights& lights, const DirectionalShadow* shadow, const Environment* environment);
        // The depth texture of the shadow map and the groups that hold it. A map of the size of the quality, or 1 by 1 without shadows.
        void createShadowMap(uint32_t resolution);
        // The groups of the frames: the uniforms, the shadow map and the two cubes of `boundEnvironment_` (or an empty cube when it is null).
        void createFrameGroups();
        void adaptShadowMap();
        // The scene image, and the pipelines that draw into it, are made for one size, one sample count and one format. When any changes, they are made again.
        [[nodiscard]] Rhi::Format sceneFormat() const noexcept { return hdr_ ? Rhi::Format::Rgba16Float : Rhi::Format::Rgba8Srgb; }
        void createSceneTexture();
        void createPipeline();
        void adaptScene();

        Rhi::Device& device_;
        Rhi::RenderTarget& target_;
        const AssetsImpl& assets_;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout_; // set 0: per-frame uniforms and the shadow map
        // The mesh pipelines: opaque or blended (alpha mixing, no depth writes), each with back faces culled or drawn (double-sided materials).
        const Rhi::Pipeline& pipelineFor(const Material& material) const noexcept;
        std::unique_ptr<Rhi::Pipeline> pipelines_[2][2]; // [blended][doubleSided]
        uint32_t samples_;            // what the scene is anti-aliased with
        uint32_t pipelineSamples_{0}; // the sample count the pipelines were made for (0: not made yet)
        std::unique_ptr<Rhi::RenderTexture> scene_; // the HDR image the scene is drawn into
        std::unique_ptr<ToneMapPass> toneMap_;
        bool hdr_{true};
        float exposureStops_{0.0f};
        ToneMapper toneMapper_{ToneMapper::Aces}; // what the settings say, as soon as there are settings (SettingsController)
        ShadowQuality shadowQuality_{ShadowQuality::Off};
        std::unique_ptr<Rhi::RenderTexture> shadowMap_;  // depth only
        std::unique_ptr<Rhi::Pipeline> shadowPipeline_;  // draws meshes into it, with no colour
        bool shadowMapNeedsClear_{true};                 // a map that is not drawn every frame (no shadows) is cleared once, so it can be read
        // The scene's environment: the cubes bound in the frame groups (an empty one without), and the drawing of the cubes.
        std::unique_ptr<EnvironmentBuilder> environmentBuilder_;
        std::unique_ptr<Rhi::RenderTexture> emptyCube_;  // one pixel, black, per face
        bool emptyCubeNeedsClear_{true};
        const Environment* boundEnvironment_{nullptr};
        bool environmentLighting_{true};
        std::unique_ptr<Rhi::Pipeline> skyPipeline_;     // the background
        std::vector<FrameResources> frames_;
        std::unique_ptr<DebugRenderer> debug_;     // made the first time debug lines are drawn
        std::unique_ptr<OverlayRenderer> overlay_; // made the first time an overlay is drawn
        OverlayBuilder overlayBuilder_;
    };

} // Lens::Internal
