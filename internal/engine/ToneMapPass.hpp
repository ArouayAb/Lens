#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/ToneMapping.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The last step of drawing a scene: reads the HDR image the scene was drawn into, applies the exposure and a tone curve, and writes the result
    // into the pass that is open (the window's, or a picture's). It draws one full-screen triangle with no vertex data.
    class ToneMapPass : Immovable {
    public:
        // The pass will draw into a target of the format and depth format of `target`. The device and the source must outlive it.
        ToneMapPass(Rhi::Device& device, const Rhi::RenderTarget& target);

        // The image to read. Call it again when the scene image is made again (the bind groups point to the old one). Without bloom, drawing uses this image only.
        void setSource(const Rhi::RenderTexture& scene);

        // The glow to add to the scene (see BloomPass): an image read with the same coordinates as the scene's, of any size. Call it again when either is made again, after setSource.
        void setBloom(const Rhi::RenderTexture& bloom);

        // Draws into the pass that is open on `commandList`. Needs setSource first. `exposureStops`: +1 doubles the light, -1 halves it. `bloom`: how much of the glow is added to the scene's light
        // (0: none, and then nothing of it is read: the glow need not exist); it needs setBloom first when it is more than 0.
        void draw(Rhi::CommandList& commandList, float exposureStops, ToneMapper mapper, float bloom = 0.0f);

    private:
        // What the shader reads as push constants. Must match `Push` in tonemap.frag.
        struct Push {
            float exposure;
            uint32_t mapper;
            float bloom;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::BindGroup> group_;      // over the source, which is read twice (the second read is multiplied by 0)
        std::unique_ptr<Rhi::BindGroup> bloomGroup_; // over the source and the glow
        const Rhi::RenderTexture* scene_{nullptr};
    };

} // Lens::Internal
