#pragma once

#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include "rhi/Device.hpp"
#include <memory>

namespace Lens::Internal {

    // A mesh on the GPU: one buffer of vertices and one of indices.
    class Mesh : Immovable {
    public:
        Mesh(Rhi::Device& device, const MeshData& data);

        [[nodiscard]] uint32_t indexCount() const noexcept { return indexCount_; }
        // Memory of the two buffers.
        [[nodiscard]] uint64_t bytes() const noexcept { return vertices_->size() + indices_->size(); }

        // The smallest box around the vertices, in the mesh's own space (both corners are zero for a mesh without vertices).
        [[nodiscard]] const Vec3& boundsMin() const noexcept { return boundsMin_; }
        [[nodiscard]] const Vec3& boundsMax() const noexcept { return boundsMax_; }

        // Binds the buffers and draws all triangles once. A pipeline must be set already.
        void draw(Rhi::CommandList& commandList) const;
        // The two steps of it apart, for drawing the mesh many times: bind its buffers (once), then draw `instanceCount` instances of it (as many times as the draws need), instance i reading the
        // per-instance data at position firstInstance + i. A pipeline must be set, and an instance buffer if it has per-instance data.
        void bind(Rhi::CommandList& commandList) const;
        void drawInstances(Rhi::CommandList& commandList, uint32_t instanceCount, uint32_t firstInstance) const;

    private:
        std::unique_ptr<Rhi::Buffer> vertices_;
        std::unique_ptr<Rhi::Buffer> indices_;
        uint32_t indexCount_;
        Vec3 boundsMin_;
        Vec3 boundsMax_;
    };

} // Lens::Internal
