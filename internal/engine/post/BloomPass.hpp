#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <vector>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Bloom: light that is brighter than white glows, as it does in a camera and in the eye. The scene's HDR image is cut to what is brighter than the threshold, made smaller step by step (each
    // half the size of the one before, with a wide soft filter) and then made bigger again, adding at every step the image of that size from the way down: the sum is a bright core with a wide soft
    // halo around it. The tone mapping adds it to the scene (ToneMapPass).
    //
    // Every step is a pass of its own into a small image: about two passes for each level, five or six levels. Their images are made when the source is set, and again when it is.
    class BloomPass : Immovable {
    public:
        explicit BloomPass(Rhi::Device& device);

        // The scene image to take the glow of. Makes the images of the chain for its size, and the bind groups over them. Call it again when the scene image is made again.
        void setSource(const Rhi::RenderTexture& scene);

        // Records the passes (outside any pass that is open): afterwards `result()` holds the glow, at half the size of the source. Needs setSource first, and the source drawn.
        void record(Rhi::CommandList& commandList);

        // The glow: readable once record has run in the frame.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        // How many levels the chain has for a source of this size (0 for none).
        [[nodiscard]] static uint32_t levelsFor(Rhi::Extent source);
        // How many levels the chain has now (0 before the first setSource).
        [[nodiscard]] size_t levels() const noexcept { return down_.size(); }

        // The light brighter than this glows (1 is white), over a soft edge as wide as `knee` either side of it.
        static constexpr float threshold = 1.0f;
        static constexpr float knee = 0.5f;

    private:
        // What the shaders read as push constants. Must match `Push` in bloomdown.frag and bloomup.frag.
        struct DownPush {
            float threshold;
            float knee;
            uint32_t first;
            float unused;
        };
        struct UpPush {
            float radius;
            float unused[3];
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> oneLayout_; // one image
        std::unique_ptr<Rhi::BindGroupLayout> twoLayout_; // two images
        std::unique_ptr<Rhi::Pipeline> downPipeline_;
        std::unique_ptr<Rhi::Pipeline> upPipeline_;
        // The way down: level 0 is half the size of the source, each next half the size of the one before.
        std::vector<std::unique_ptr<Rhi::RenderTexture>> down_;
        // The way up: up_[i] is what is made at the size of level i from up_[i + 1] (or down_.back()) and down_[i]. The last level has none (it is down_.back() itself).
        std::vector<std::unique_ptr<Rhi::RenderTexture>> up_;
        std::vector<std::unique_ptr<Rhi::BindGroup>> downGroups_; // downGroups_[i] reads the image that level i is made from
        std::vector<std::unique_ptr<Rhi::BindGroup>> upGroups_;   // upGroups_[i] reads the smaller image and down_[i]
    };

} // Lens::Internal
