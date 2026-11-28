#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Ambient occlusion in screen space: how much of the sky above each pixel is hidden by what is near it. It reads the depth image (see DepthPass) and makes two images of its own, the size of the picture:
    //   occlusion          sixteen points in a half sphere above each pixel, looked up in that depth
    //   blur               the 4 by 4 average of it, that does not cross the edge of a surface
    // The scene's shader multiplies the ambient light by the result.
    class AoPass : Immovable {
    public:
        explicit AoPass(Rhi::Device& device);

        // Makes the images for this depth image (the size of it) and what reads it. Returns true if they are new ones (whatever binds `result()` has to bind the new one); does nothing, and returns false,
        // when it is the depth image it was made for. The GPU is waited for when they are replaced. Call it again when the depth image is made again.
        bool adapt(const Rhi::RenderTexture& depthNormals);

        // What the pass needs of the camera and the settings.
        struct View {
            float projectionX;   // the projection matrix's [0][0]
            float projectionY;   // and [1][1] (negative: clip space points down)
            float radius;        // metres
            float intensity;
        };

        // Records the two passes (outside any pass that is open). The depth image must have been made in the frame.
        void record(Rhi::CommandList& commandList, const View& view);

        // The occlusion: white where nothing is hidden. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        // The memory of the images, in bytes.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            float projectionX;
            float projectionY;
            float radius;
            float intensity;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> oneLayout_;
        std::unique_ptr<Rhi::BindGroupLayout> twoLayout_;
        std::unique_ptr<Rhi::Pipeline> occlusionPipeline_;
        std::unique_ptr<Rhi::Pipeline> blurPipeline_;
        const Rhi::RenderTexture* depth_{nullptr};      // the depth image the groups were made for
        std::unique_ptr<Rhi::RenderTexture> raw_;       // the occlusion before the blur
        std::unique_ptr<Rhi::RenderTexture> blurred_;   // the result
        std::unique_ptr<Rhi::BindGroup> occlusionGroup_; // reads the depth image
        std::unique_ptr<Rhi::BindGroup> blurGroup_;      // reads the raw occlusion and the depth image
        uint64_t bytes_{0};
    };

} // Lens::Internal
