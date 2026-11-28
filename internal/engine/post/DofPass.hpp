#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Depth of field: the scene image with what is not at the focus distance blurred, into an image of its own that the tone mapping reads instead of the sharp one. The distance of each pixel comes from the depth
    // image (see DepthPass). One full-screen pass.
    class DofPass : Immovable {
    public:
        explicit DofPass(Rhi::Device& device);

        // The scene image to blur and the depth image, and the image the result is made into (the size of the scene image). Call it again when either is made again. The GPU is waited for.
        void setSource(const Rhi::RenderTexture& scene, const Rhi::RenderTexture& depthNormals);

        struct View {
            float focusDistance; // metres
            float aperture;      // the f-number
            float maxBlur;       // pixels
        };

        // Records the pass (outside any pass that is open). The scene image must be drawn and the depth image made in the frame. `pictureHeight` is the height of the picture in pixels: the blur is made
        // in pixels, and the lens is a share of the height.
        void record(Rhi::CommandList& commandList, const View& view, uint32_t pictureHeight);

        // How many pixels of blur a lens of this aperture gives, at most, for a picture of this height, before the limit: the height over twenty times the f-number.
        [[nodiscard]] static float strengthFor(float aperture, uint32_t pictureHeight);

        // The blurred scene. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            float focus;
            float strength;
            float maxBlur;
            float unused;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::RenderTexture> blurred_;
        std::unique_ptr<Rhi::BindGroup> group_;
        uint64_t bytes_{0};
    };

} // Lens::Internal
