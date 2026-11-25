#include "VertexBuffer.hpp"

#include <utility>

namespace Lens {

    VertexBuffer::VertexBuffer(const Allocator& allocator, const Device& device, std::vector<Vertex> vertices) :
        vertices_(std::move(vertices)),
        buffer_(Buffer::createDeviceLocal(
                allocator, device, vertices_.data(), sizeof(Vertex) * vertices_.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT))
    {
    }

} // Lens
