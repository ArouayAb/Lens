#include <lens/engine/Mesh.hpp>

namespace Lens::Engine {

    Mesh::Mesh(Rhi::Device& device, const MeshData& data) :
        vertices_(device.createBuffer(
                {sizeof(Vertex) * data.vertices.size(), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::GpuOnly},
                data.vertices.data())),
        indices_(device.createBuffer(
                {sizeof(uint32_t) * data.indices.size(), Rhi::BufferUsage::Index, Rhi::MemoryKind::GpuOnly},
                data.indices.data())),
        indexCount_(static_cast<uint32_t>(data.indices.size()))
    {
    }

    void Mesh::draw(Rhi::CommandList& commandList) const
    {
        commandList.setVertexBuffer(*vertices_);
        commandList.setIndexBuffer(*indices_);
        commandList.drawIndexed(indexCount_);
    }

} // Lens::Engine
