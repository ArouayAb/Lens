#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Reflections in screen space: a surface that reflects shows what the picture itself has in the direction of the mirror. A ray is marched for each pixel through the depth image (see DepthPass: the
    // depth image holds the normal, the reflectivity and the distance), and where it meets something its colour is read from the scene image. The result is the light to add to the scene, in an image the
    // size of the picture: the tone mapping adds it (ToneMapPass).
    class SsrPass : Immovable {
    public:
        explicit SsrPass(Rhi::Device& device);

        // The scene image to read and the depth image to march through, and the image the reflections are made into (the size of the scene image). Call it again when either image is made again. The GPU
        // is waited for.
        void setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals);

        // What the pass needs of the camera and the settings.
        struct View {
            float projectionX;  // the projection matrix's [0][0]
            float projectionY;  // and [1][1] (negative)
            float distance;     // how far a ray goes, in metres
            float intensity;
        };

        // Records the pass (outside any pass that is open). The scene image must have been drawn, and the depth image made, in the frame.
        void record(Rhi::CommandList& commandList, const View& view);

        // The reflections: black where there are none. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        // The memory of the image, in bytes.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            float projectionX;
            float projectionY;
            float distance;
            float intensity;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::RenderTexture> reflections_;
        std::unique_ptr<Rhi::BindGroup> group_;
        uint64_t bytes_{0};
    };

} // Lens::Internal
