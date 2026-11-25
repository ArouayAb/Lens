#include <lens/rhi/vulkan/Mesh.hpp>

namespace Lens::Rhi::Vulkan {

    Mesh::Mesh(const Allocator& allocator, const Device& device, const MeshData& data) :
        vertices_(Buffer::createDeviceLocal(allocator, device, data.vertices.data(),
                                            sizeof(Vertex) * data.vertices.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)),
        indices_(Buffer::createDeviceLocal(allocator, device, data.indices.data(),
                                           sizeof(uint32_t) * data.indices.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT)),
        indexCount_(static_cast<uint32_t>(data.indices.size()))
    {
    }

    void Mesh::draw(VkCommandBuffer commandBuffer) const
    {
        const VkBuffer vertexBuffers[] = {vertices_->handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, vertexBuffers, offsets);
        vkCmdBindIndexBuffer(commandBuffer, indices_->handle(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(commandBuffer, indexCount_, 1, 0, 0, 0);
    }

} // Lens::Rhi::Vulkan
