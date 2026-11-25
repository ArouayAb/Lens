#include <lens/rhi/vulkan/VertexBuffer.hpp>

#include <utility>

namespace Lens::Rhi::Vulkan {

    VertexBuffer::VertexBuffer(const Allocator& allocator, const Device& device, std::vector<Vertex> vertices) :
        vertices_(std::move(vertices)),
        buffer_(Buffer::createDeviceLocal(
                allocator, device, vertices_.data(), sizeof(Vertex) * vertices_.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT))
    {
    }

} // Lens::Rhi::Vulkan
