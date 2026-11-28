#pragma once

#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Global illumination in screen space: light that bounces off what is on the screen onto other things on the screen, one bounce. Four steps, each into an image half the size of the picture (the light
    // is soft, so it does not need more, and the rays are the cost):
    //   trace     four rays from every pixel through the depth image (see DepthPass); where one meets a surface, the light of that surface is read from the picture of the LAST frame
    //   temporal  blended with what the earlier frames found, along the velocity of the depth pass, so the noise of four rays settles
    //   blur      5 by 5, which does not cross the edge of a surface
    // The scene's shader reads the result and adds it to the diffuse light (times the colour of the surface). It is made before the scene is drawn, which is why it reads the last frame.
    class SsgiPass : Immovable {
    public:
        explicit SsgiPass(Rhi::Device& device);

        // Makes the images for a picture of this size (half of it). Returns true if they are new ones (whatever binds `result()` has to bind the new one); does nothing, and returns false, for the size it
        // has. The GPU is waited for when they are replaced. The history starts over.
        bool adapt(Rhi::Extent extent);

        // The picture of the last frame to take the light from and the depth image (the depth pass's, with its velocity: attachment 1). Call it again when either is made again. The GPU is waited for.
        void setSource(const Rhi::RenderTexture& radiance, const Rhi::RenderTexture& depthNormals);

        struct View {
            Mat4 reproject;   // a point in this frame's camera space -> the last frame's clip space (TaaMath's reprojection)
            float projX;      // the projection's [0][0] and [1][1], without any shift
            float projY;
            float radius;     // how far a ray goes, in metres
            float intensity;  // how much of the light found is kept
            float history;    // how much of the earlier frames stays, from 0 to 1
            uint32_t frame;   // the number of the frame: the rays change with it
            bool radianceReady{true}; // the picture of the last frame was drawn (not the first frame, and not the one after the image it is is made again): without it only the result is cleared
        };

        // Records the passes (outside any pass that is open). The depth image must be made in the frame, and the source drawn before it.
        void record(Rhi::CommandList& commandList, const View& view);

        // The light to add to the diffuse light, in HDR, black where nothing was found; and in the alpha the share of the rays that met a surface (0 to 1), where the light from further away should give way to
        // this. Readable once record has run (and after adapt: the first record clears it, to nothing at all).
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct TracePush {
            float projX;
            float projY;
            float radius;
            float intensity;
            float frame;
            float unused[3];
        };
        struct TemporalPush {
            Mat4 reproject;
            float projX;
            float projY;
            float keep;
            float unused;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> traceLayout_, temporalLayout_, blurLayout_;
        std::unique_ptr<Rhi::Pipeline> tracePipeline_, temporalPipeline_, blurPipeline_;
        std::unique_ptr<Rhi::RenderTexture> raw_;      // what the rays found
        std::unique_ptr<Rhi::RenderTexture> accum_;    // blended with the history
        std::unique_ptr<Rhi::RenderTexture> result_;   // blurred: the result, and the history of the next frame
        std::unique_ptr<Rhi::BindGroup> traceGroup_, temporalGroup_, blurGroup_;
        uint64_t bytes_{0};
        bool resultDrawn_{false};  // the result has been drawn into at least once (it is read as the history)
        bool hasHistory_{false};
    };

} // Lens::Internal
