#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <vector>
#include "engine/OverlayContent.hpp"
#include "engine/OverlayFont.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Draws the overlay's rectangles (see OverlayBuilder) over a picture, with a pipeline of its own: 2D, no depth test,
    // alpha blending. It owns the font (baked at a size that fits the picture), a vertex buffer for each frame in flight
    // and one shared index buffer. The device must outlive it.
    class OverlayRenderer : Immovable {
    public:
        // More rectangles than this are left out (a panel of text and a graph needs about 800).
        static constexpr uint32_t maxQuads = 2048;

        OverlayRenderer(Rhi::Device& device, const Rhi::RenderTarget& target);

        // The font at this pixel height, baked (and uploaded) the first time and again whenever the height changes, which is rare
        // now that it depends on the screen's pixel density and the user's overlay scale and not on the size of the window
        // (it happens when the window moves to another screen or the scale is changed). Waits for the GPU to replace the old one.
        const OverlayFont& font(int pixelHeight);

        // Records the draw into a command list that is inside beginRendering. `frame` is RenderTarget::frameIndex().
        // Returns how many rectangles were drawn.
        uint32_t draw(Rhi::CommandList& commandList, uint32_t frame, Rhi::Extent screen, const OverlayBuilder& overlay);

    private:
        Rhi::Device& device_;
        std::unique_ptr<OverlayFont> font_;
        std::unique_ptr<Rhi::Texture> atlas_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::BindGroup> atlasGroup_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::Buffer> indices_;                  // the same for every frame: 0 1 2 0 2 3, 4 5 6 4 6 7, ...
        std::vector<std::unique_ptr<Rhi::Buffer>> vertices_;    // one per frame in flight, rewritten every frame
    };

} // Lens::Internal
