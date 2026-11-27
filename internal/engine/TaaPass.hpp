#pragma once

#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Temporal anti-aliasing: the scene image of this frame (drawn shifted by a fraction of a pixel, see TaaMath) blended with the result of the frames before, into an image of its own that everything after
    // it (depth of field, reflections, glow, tone mapping) reads instead of the scene image. The depth image (see DepthPass) and its velocity image tell where each pixel was in the last frame. Two full-screen passes: the
    // blend, and a copy of its result to the history for the next frame.
    class TaaPass : Immovable {
    public:
        explicit TaaPass(Rhi::Device& device);

        // The scene image, the depth image, and the images made for them (the size of the scene image). Call it again when either is made again: the history starts over. The GPU is waited for.
        void setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals);

        struct View {
            Mat4 reproject; // a point in this frame's camera space -> the last frame's clip space (TaaMath's reprojection)
            float projX;    // the projection's [0][0] and [1][1], without the shift
            float projY;
            float history;  // how much of the earlier frames stays, from 0 to 1
        };

        // Records the passes (outside any pass that is open). The scene image must be drawn and the depth image made in the frame. The first frame after setSource, or after `forgetHistory`, has no history to
        // blend with and is the scene image as it is.
        void record(Rhi::CommandList& commandList, const View& view);

        // Opens a pass that draws over the result, keeping what is in it, and closes it: for what must not be in the history (it would be smeared by it, and has no velocity): the particles. Call them after
        // `record`, outside any pass. What is drawn is read by the passes after, but is not in the history of the next frame.
        void beginOver(Rhi::CommandList& commandList);
        void endOver(Rhi::CommandList& commandList);

        // The next frame starts over (the camera was moved somewhere else: what was seen before has nothing to do with what is seen now).
        void forgetHistory() noexcept { hasHistory_ = false; }

        // The result. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            Mat4 reproject;
            float projX;
            float projY;
            float keep;
            float unused;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::BindGroupLayout> copyLayout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::Pipeline> copyPipeline_;
        std::unique_ptr<Rhi::RenderTexture> result_;
        std::unique_ptr<Rhi::RenderTexture> history_;
        std::unique_ptr<Rhi::BindGroup> group_;
        std::unique_ptr<Rhi::BindGroup> copyGroup_;
        uint64_t bytes_{0};
        bool hasHistory_{false};
    };

} // Lens::Internal
