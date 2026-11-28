#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <vector>
#include "engine/scene/DebugDrawImpl.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Draws the debug lines of a frame with a pipeline of its own: lines, depth tested but not depth written, seen through the camera of the
    // frame (it uses the per-frame data the scene is drawn with). Owns a vertex buffer for each frame in flight. The device must outlive it.
    class DebugRenderer : Immovable {
    public:
        // `frameLayout` is the layout of the per-frame bind group (camera and lights), set 0 of the debug shaders.
        // Draws into passes that draw into `scene` (its formats and sample count are the pipeline's); `framesInFlight` buffers are kept.
        DebugRenderer(Rhi::Device& device, const Rhi::RenderTexture& scene, uint32_t framesInFlight, const Rhi::BindGroupLayout& frameLayout);

        // Records the draw into a command list that is inside beginRendering. Returns how many lines were drawn.
        uint32_t draw(Rhi::CommandList& commandList, uint32_t frame, const std::vector<DebugVertex>& vertices, const Rhi::BindGroup& frameGroup);

    private:
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::vector<std::unique_ptr<Rhi::Buffer>> vertexBuffers_; // one per frame in flight
    };

} // Lens::Internal
