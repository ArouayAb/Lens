#pragma once

#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include <vector>
#include "engine/AssetsImpl.hpp"
#include "engine/DebugRenderer.hpp"
#include "engine/FrameUniforms.hpp"
#include "engine/MaterialUniforms.hpp"
#include "engine/Lights.hpp"
#include "engine/OverlayContent.hpp"
#include "engine/OverlayRenderer.hpp"
#include "engine/SceneImpl.hpp"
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
    class Renderer : Immovable {
    public:
        // The device, target and assets must outlive the renderer.
        Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets);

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

        // Writes the frame's uniforms and returns where the camera is (blended objects are sorted by their distance to it).
        Vec3 updateUniforms(uint32_t frame, const SceneImpl& scene);
        // Pipelines are made for one sample count (the anti-aliasing of the target). When the target's count changes they are made again.
        void createPipeline();
        void adaptToTargetSamples();

        Rhi::Device& device_;
        Rhi::RenderTarget& target_;
        const AssetsImpl& assets_;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout_; // set 0: per-frame uniforms
        // The mesh pipelines: opaque or blended (alpha mixing, no depth writes), each with back faces culled or drawn (double-sided materials).
        const Rhi::Pipeline& pipelineFor(const Material& material) const noexcept;
        std::unique_ptr<Rhi::Pipeline> pipelines_[2][2]; // [blended][doubleSided]
        uint32_t pipelineSamples_{1}; // the sample count the pipelines were made for
        std::vector<FrameResources> frames_;
        std::unique_ptr<DebugRenderer> debug_;     // made the first time debug lines are drawn
        std::unique_ptr<OverlayRenderer> overlay_; // made the first time an overlay is drawn
        OverlayBuilder overlayBuilder_;
    };

} // Lens::Internal
