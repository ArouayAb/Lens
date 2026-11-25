#pragma once

#include <lens/common/Immovable.hpp>
#include <lens/rhi/Resources.hpp>
#include <array>
#include <cstdint>

namespace Lens::Rhi {

    struct RenderingDesc {
        std::array<float, 4> clearColor{0.0f, 0.0f, 0.0f, 1.0f};
        float clearDepth{1.0f}; // 1.0 is the far plane
    };

    // Records the commands of one frame. Obtained from RenderTarget::beginFrame and valid until endFrame.
    class CommandList : public Immovable {
    public:
        virtual ~CommandList() = default;

        // Starts drawing into the target's colour and depth images (both cleared). The viewport covers the target.
        virtual void beginRendering(const RenderingDesc& desc) = 0;
        virtual void endRendering() = 0;

        virtual void setPipeline(const Pipeline& pipeline) = 0;
        virtual void setBindGroup(uint32_t set, const BindGroup& group) = 0;
        virtual void pushConstants(const void* data, uint32_t size) = 0;

        virtual void setVertexBuffer(const Buffer& buffer) = 0;
        virtual void setIndexBuffer(const Buffer& buffer) = 0; // 32-bit indices
        virtual void drawIndexed(uint32_t indexCount) = 0;
    };

} // Lens::Rhi
