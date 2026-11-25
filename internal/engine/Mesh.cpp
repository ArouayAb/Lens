#include "engine/Mesh.hpp"
#include "util/Log.hpp"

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
