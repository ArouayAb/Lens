#pragma once

#include <vulkan/vulkan_core.h>
#include <memory>
#include <vector>
#include "Allocator.hpp"
#include "Buffer.hpp"
#include "Device.hpp"
#include "Vertex.hpp"
#include "VkUtils.hpp"

namespace Lens {

    // The vertices of a shape, copied into GPU-only memory.
    class VertexBuffer : Immovable {
    public:
        VertexBuffer(const Allocator& allocator, const Device& device, std::vector<Vertex> vertices);

        [[nodiscard]] VkBuffer handle() const noexcept { return buffer_->handle(); }
        [[nodiscard]] uint32_t vertexCount() const noexcept { return static_cast<uint32_t>(vertices_.size()); }

    private:
        std::vector<Vertex> vertices_;
        std::unique_ptr<Buffer> buffer_;
    };

} // Lens
