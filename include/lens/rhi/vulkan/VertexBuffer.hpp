#pragma once

#include <vulkan/vulkan_core.h>
#include <memory>
#include <vector>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/Buffer.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Vertex.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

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

} // Lens::Rhi::Vulkan
