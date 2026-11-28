#include "engine/geometry/Mesh.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    Mesh::Mesh(Rhi::Device& device, const MeshData& data) :
        vertices_(device.createBuffer({sizeof(Vertex) * data.vertices.size(), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::GpuOnly}, data.vertices.data()))
    {
        const auto addLevel = [&](const std::vector<uint32_t>& indices, float error) {
            levels_.push_back({device.createBuffer({sizeof(uint32_t) * indices.size(), Rhi::BufferUsage::Index, Rhi::MemoryKind::GpuOnly}, indices.data()), static_cast<uint32_t>(indices.size()), error});
            errors_.push_back(error);
            bytes_ += sizeof(uint32_t) * indices.size();
        };
        addLevel(data.indices, 0.0f);
        for (const MeshLod& lod : data.lods) addLevel(lod.indices, lod.error);
        bytes_ += vertices_->size();

        if (!data.vertices.empty()) {
            boundsMin_ = boundsMax_ = data.vertices.front().position;
            for (const Vertex& vertex : data.vertices) {
                boundsMin_ = {std::min(boundsMin_.x, vertex.position.x), std::min(boundsMin_.y, vertex.position.y), std::min(boundsMin_.z, vertex.position.z)};
                boundsMax_ = {std::max(boundsMax_.x, vertex.position.x), std::max(boundsMax_.y, vertex.position.y), std::max(boundsMax_.z, vertex.position.z)};
            }
            const Vec3 extent = boundsMax_ - boundsMin_;
            radius_ = 0.5f * std::sqrt(extent.x * extent.x + extent.y * extent.y + extent.z * extent.z);
        }
    }

    void Mesh::draw(Rhi::CommandList& commandList) const
    {
        bind(commandList, 0);
        commandList.drawIndexed(levels_.front().indexCount);
    }

    void Mesh::bind(Rhi::CommandList& commandList, size_t level) const
    {
        commandList.setVertexBuffer(*vertices_);
        commandList.setIndexBuffer(*levels_[std::min(level, levels_.size() - 1)].indices);
    }

    void Mesh::drawInstances(Rhi::CommandList& commandList, uint32_t instanceCount, uint32_t firstInstance, size_t level) const
    {
        commandList.drawIndexedInstanced(levels_[std::min(level, levels_.size() - 1)].indexCount, instanceCount, firstInstance);
    }

} // Lens::Internal
