#pragma once

#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Motion blur from the camera's movement: the picture averaged along the way each pixel moved since the last frame (the velocity image of the depth pass, see DepthPass; for what was not drawn the camera's two
    // matrices, see TaaMath's reprojection), into an image of its own that the tone mapping reads. One full-screen pass.
    class MotionBlurPass : Immovable {
    public:
        explicit MotionBlurPass(Rhi::Device& device);

        // The image to blur and the depth image, and the image the result is made into (the size of the first). Call it again when either is made again. The GPU is waited for.
        void setSource(const Rhi::RenderTexture& source, const Rhi::RenderTexture& depthNormals);

        struct View {
            Mat4 reproject;  // a point in this frame's camera space -> the last frame's clip space
            float projX;     // the projection's [0][0] and [1][1], without any shift
            float projY;
            float strength;  // the share of the frame's movement that is blurred, 0 to 1
            float maxPixels; // the longest the blur is, in pixels
        };

        // Records the pass (outside any pass that is open). The image must be drawn and the depth image made in the frame.
        void record(Rhi::CommandList& commandList, const View& view);

        // The blurred picture. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            Mat4 reproject;
            float projX;
            float projY;
            float strength;
            float maxPixels;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::RenderTexture> blurred_;
        std::unique_ptr<Rhi::BindGroup> group_;
        uint64_t bytes_{0};
    };

} // Lens::Internal
