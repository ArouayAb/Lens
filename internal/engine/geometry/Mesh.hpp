#pragma once

#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include "rhi/Device.hpp"
#include <algorithm>
#include <memory>
#include <span>
#include <vector>

namespace Lens::Internal {

    // A mesh on the GPU: one buffer of vertices and a buffer of indices for each level of detail (the full mesh, then the coarser ones, which use the same vertices).
    class Mesh : Immovable {
    public:
        Mesh(Rhi::Device& device, const MeshData& data);

        // The indices of the full mesh.
        [[nodiscard]] uint32_t indexCount() const noexcept { return levels_.front().indexCount; }
        // How many levels of detail there are (at least 1), the number of indices of a level, and its error (a share of the mesh's size: 0 for the full mesh, then bigger and bigger).
        [[nodiscard]] size_t levelCount() const noexcept { return levels_.size(); }
        [[nodiscard]] uint32_t indexCount(size_t level) const noexcept { return levels_[std::min(level, levels_.size() - 1)].indexCount; }
        // The errors of all the levels, the full mesh first (0), growing.
        [[nodiscard]] std::span<const float> levelErrors() const noexcept { return errors_; }
        [[nodiscard]] float levelError(size_t level) const noexcept { return levels_[std::min(level, levels_.size() - 1)].error; }
        // Memory of the buffers.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }
        // Half the length of the diagonal of the box around the vertices: the size that the errors of the levels are shares of.
        [[nodiscard]] float radius() const noexcept { return radius_; }

        // The smallest box around the vertices, in the mesh's own space (both corners are zero for a mesh without vertices).
        [[nodiscard]] const Vec3& boundsMin() const noexcept { return boundsMin_; }
        [[nodiscard]] const Vec3& boundsMax() const noexcept { return boundsMax_; }

        // Binds the buffers and draws all triangles once. A pipeline must be set already.
        void draw(Rhi::CommandList& commandList) const;
        // The two steps of it apart, for drawing the mesh many times: bind its buffers (once), then draw `instanceCount` instances of it (as many times as the draws need), instance i reading the
        // per-instance data at position firstInstance + i. A pipeline must be set, and an instance buffer if it has per-instance data.
        void bind(Rhi::CommandList& commandList) const { bind(commandList, 0); }
        void drawInstances(Rhi::CommandList& commandList, uint32_t instanceCount, uint32_t firstInstance) const { drawInstances(commandList, instanceCount, firstInstance, 0); }
        // The same for a level of detail (a level past the last is the last): the vertices are the same, the indices are the level's.
        void bind(Rhi::CommandList& commandList, size_t level) const;
        void drawInstances(Rhi::CommandList& commandList, uint32_t instanceCount, uint32_t firstInstance, size_t level) const;

    private:
        struct Level {
            std::unique_ptr<Rhi::Buffer> indices;
            uint32_t indexCount;
            float error;
        };

        std::unique_ptr<Rhi::Buffer> vertices_;
        std::vector<Level> levels_;
        std::vector<float> errors_;
        uint64_t bytes_{0};
        float radius_{0.0f};
        Vec3 boundsMin_;
        Vec3 boundsMax_;
    };

} // Lens::Internal
