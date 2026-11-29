#pragma once

#include <lens/core/Immovable.hpp>
#include "rhi/Resources.hpp"
#include <array>
#include <cstdint>

namespace Lens::Rhi {

    struct RenderingDesc {
        std::array<float, 4> clearColor{0.0f, 0.0f, 0.0f, 1.0f};
        float clearDepth{1.0f}; // 1.0 is the far plane
        // Draw over what the render texture has instead of clearing it first (to put something onto a finished picture). Only for a flat, single-sample render texture that has been drawn into and
        // whose pass has ended; its extra images are kept too. Its depth is cleared as ever.
        bool keepColor{false};
    };

    // Records the commands of one frame. Obtained from RenderTarget::beginFrame and valid until endFrame.
    class CommandList : public Immovable {
    public:
        virtual ~CommandList() = default;

        // Names a stretch of commands. Capture tools (RenderDoc, Xcode) show the names, and the GPU time of every region is measured and
        // reported by RenderTarget::gpuTimings. Regions may nest and may be used inside or outside of beginRendering; every
        // beginRegion needs its endRegion before the frame ends.
        virtual void beginRegion(const char* name) = 0;
        virtual void endRegion() = 0;

        // Starts drawing into the target's colour and depth images (both cleared). The viewport covers the target.
        virtual void beginRendering(const RenderingDesc& desc) = 0;
        // Starts drawing into a render texture instead (colour, and depth if it has some; both cleared). The viewport covers the texture. Pipelines
        // must be made for its formats and sample count. endRendering() makes the texture readable by the passes that follow.
        virtual void beginRendering(RenderTexture& target, const RenderingDesc& desc) = 0;
        // The same for one face (0 to 5) and mip level of a cube texture; the viewport covers that level. Every face and level that is drawn into
        // moves to the readable state when its pass ends; the cube can be read once all of them have been drawn.
        virtual void beginRendering(RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc) = 0;
        virtual void endRendering() = 0;
        // Limits the drawing of the pass that is open to a rectangle of the target, in pixels from its top left corner: what the next draws put on the picture goes only there, and the
        // depth range stays 0 to 1. A pass starts with the whole target, so this is only needed to draw into a part of it (the tile of an atlas). Throws for an empty rectangle, or one that is not
        // inside a render texture that is being drawn into.
        virtual void setViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;

        virtual void setPipeline(const Pipeline& pipeline) = 0;
        virtual void setBindGroup(uint32_t set, const BindGroup& group) = 0;
        virtual void pushConstants(const void* data, uint32_t size) = 0;

        virtual void setVertexBuffer(const Buffer& buffer) = 0;
        virtual void setIndexBuffer(const Buffer& buffer) = 0; // 32-bit indices
        // The per-instance data of the next draws (a pipeline with an instance layout needs it): `buffer` holds one instance's values after another, as the pipeline's instance layout says.
        virtual void setInstanceBuffer(const Buffer& buffer) = 0;
        virtual void drawIndexed(uint32_t indexCount) = 0;
        // Draws the indexed mesh `instanceCount` times, in one call. Instance i reads the values at position firstInstance + i of the instance buffer.
        virtual void drawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t firstInstance) = 0;
        // Draws `vertexCount` vertices of the vertex buffer in order, without an index buffer (what lines are drawn with).
        virtual void draw(uint32_t vertexCount) = 0;
        // The same `instanceCount` times in one call, without an index buffer: the vertices of each instance are made by the vertex shader from the vertex number (a pipeline with no vertex layout), and
        // the per-instance data are read from the instance buffer at position firstInstance + i (billboards, particles).
        virtual void drawInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstInstance) = 0;

        // Copies the colour image of a render texture into a CpuReadable buffer, row after row without padding (Buffer::read then gives the pixels, once the frame is finished). Outside a pass. The texture must be flat,
        // single-sample, of a format with a size per pixel (not compressed), and have been drawn into already; it stays readable by shaders. Throws when the buffer is too small or is not CpuReadable.
        virtual void copyToBuffer(const RenderTexture& source, Buffer& destination) = 0;
    };

} // Lens::Rhi
