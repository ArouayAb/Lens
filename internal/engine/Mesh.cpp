#include "engine/Mesh.hpp"

#include <algorithm>

namespace Lens::Internal {

    Mesh::Mesh(Rhi::Device& device, const MeshData& data) :
        vertices_(device.createBuffer(
                {sizeof(Vertex) * data.vertices.size(), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::GpuOnly},
                data.vertices.data())),
        indices_(device.createBuffer(
                {sizeof(uint32_t) * data.indices.size(), Rhi::BufferUsage::Index, Rhi::MemoryKind::GpuOnly},
                data.indices.data())),
        indexCount_(static_cast<uint32_t>(data.indices.size()))
    {
        if (!data.vertices.empty()) {
            boundsMin_ = boundsMax_ = data.vertices.front().position;
            for (const Vertex& vertex : data.vertices) {
                boundsMin_ = {std::min(boundsMin_.x, vertex.position.x), std::min(boundsMin_.y, vertex.position.y), std::min(boundsMin_.z, vertex.position.z)};
                boundsMax_ = {std::max(boundsMax_.x, vertex.position.x), std::max(boundsMax_.y, vertex.position.y), std::max(boundsMax_.z, vertex.position.z)};
            }
        }
    }

    void Mesh::draw(Rhi::CommandList& commandList) const
    {
        bind(commandList);
        commandList.drawIndexed(indexCount_);
    }

    void Mesh::bind(Rhi::CommandList& commandList) const
    {
        commandList.setVertexBuffer(*vertices_);
        commandList.setIndexBuffer(*indices_);
    }

    void Mesh::drawInstances(Rhi::CommandList& commandList, uint32_t instanceCount, uint32_t firstInstance) const
    {
        commandList.drawIndexedInstanced(indexCount_, instanceCount, firstInstance);
    }

} // Lens::Internal
