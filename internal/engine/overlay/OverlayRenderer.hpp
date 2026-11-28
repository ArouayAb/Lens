#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <vector>
#include "engine/overlay/OverlayContent.hpp"
#include "engine/fonts/OverlayFont.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Draws the 2D rectangles of a frame (see OverlayBuilder): the game's canvas and the developer overlay. It has a pipeline of its own (2D, no depth test,
    // alpha blending), one texture atlas that holds the pictures of every font and size in use (so a frame is one draw), a vertex buffer for each frame
    // in flight and one shared index buffer. The device must outlive it.
    class OverlayRenderer : Immovable {
    public:
        // More rectangles than this are left out (a panel of text and a graph needs about 800).
        static constexpr uint32_t maxQuads = 8192;
        // The atlas is never taller than this many pixels (every GPU can make textures of this size); fonts that do not fit are not drawn.
        static constexpr uint32_t maxAtlasHeight = 8192;

        OverlayRenderer(Rhi::Device& device, const Rhi::RenderTarget& target);

        // Makes sure the atlas holds the pictures of these fonts. If one is not there, the atlas is made again with the new ones and the old ones it had (as many as
        // fit), which waits for the GPU: it happens when a size is used for the first time, which is rare. The fonts only have to live through this call.
        void prepare(const std::vector<const OverlayFont*>& fonts);

        // Where the picture of a font is in the atlas. A sheet with no font if prepare did not get this one in (it did not fit).
        [[nodiscard]] GlyphSheet sheet(const OverlayFont& font) const;

        // Records the draw into a command list that is inside beginRendering. `frame` is RenderTarget::frameIndex().
        // Returns how many rectangles were drawn.
        uint32_t draw(Rhi::CommandList& commandList, uint32_t frame, Rhi::Extent screen, const OverlayBuilder& overlay);

        // How many times the atlas was made (for tests and the statistics).
        [[nodiscard]] uint32_t atlasBuilds() const noexcept { return atlasBuilds_; }

    private:
        // One font's picture inside the atlas: copied when the font was put in, so the atlas can be made again without the font.
        struct Member {
            uint64_t id;
            ImageData picture;
            float y{0.0f}; // where it starts: the pictures are stacked
        };

        void rebuild(std::vector<Member> members);

        Rhi::Device& device_;
        std::vector<Member> members_;
        float atlasWidth_{1.0f};
        float atlasHeight_{1.0f};
        uint32_t atlasBuilds_{0};
        std::unique_ptr<Rhi::Texture> atlas_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::BindGroup> atlasGroup_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::unique_ptr<Rhi::Buffer> indices_;                  // the same for every frame: 0 1 2 0 2 3, 4 5 6 4 6 7, ...
        std::vector<std::unique_ptr<Rhi::Buffer>> vertices_;    // one per frame in flight, rewritten every frame
    };

} // Lens::Internal
