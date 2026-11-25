#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/ToneMapping.hpp"
#include "rhi/Device.hpp"
#include "util/Log.hpp"

namespace Lens::Internal {

    // The last step of drawing a scene: reads the HDR image the scene was drawn into, applies the exposure and a tone curve, and writes the result
    // into the pass that is open (the window's, or a picture's). It draws one full-screen triangle with no vertex data.
    class ToneMapPass : Immovable {
    public:
        // The pass will draw into a target of the format and depth format of `target`. The device and the source must outlive it.
        ToneMapPass(Rhi::Device& device, const Rhi::RenderTarget& target);

        // The image to read. Call it again when the scene image is made again (the bind group points to the old one).
        void setSource(const Rhi::RenderTexture& scene);

        // Draws into the pass that is open on `commandList`. Needs setSource first. `exposureStops`: +1 doubles the light, -1 halves it.
        void draw(Rhi::CommandList& commandList, float exposureStops, ToneMapper mapper);

    private:
        // What the shader reads as push constants. Must match `Push` in tonemap.frag.
        struct Push {
            float exposure;
            uint32_t mapper;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::BindGroup> group_; // over the source
    };

} // Lens::Internal
