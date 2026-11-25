#include "engine/Mesh.hpp"
#include "util/Log.hpp"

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
        LENS_LOG_BEGIN(debug, "Mesh::Mesh", device, data);
        if (!data.vertices.empty()) {
            boundsMin_ = boundsMax_ = data.vertices.front().position;
            for (const Vertex& vertex : data.vertices) {
                boundsMin_ = {std::min(boundsMin_.x, vertex.position.x), std::min(boundsMin_.y, vertex.position.y), std::min(boundsMin_.z, vertex.position.z)};
                boundsMax_ = {std::max(boundsMax_.x, vertex.position.x), std::max(boundsMax_.y, vertex.position.y), std::max(boundsMax_.z, vertex.position.z)};
            }
        }
        LENS_LOG_END(debug, "Mesh::Mesh");
    }

    void Mesh::draw(Rhi::CommandList& commandList) const
    {
        LENS_LOG_BEGIN(trace, "Mesh::draw", commandList);
        commandList.setVertexBuffer(*vertices_);
        commandList.setIndexBuffer(*indices_);
        commandList.drawIndexed(indexCount_);
        LENS_LOG_END(trace, "Mesh::draw");
    }

} // Lens::Internal
