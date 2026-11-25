#pragma once

#include <lens/common/Geometry.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>

namespace Lens::Engine {

    // A mesh on the GPU: one buffer of vertices and one of indices.
    class Mesh : Immovable {
    public:
        Mesh(Rhi::Device& device, const MeshData& data);

        [[nodiscard]] uint32_t indexCount() const noexcept { return indexCount_; }

        // Binds the buffers and draws all triangles. A pipeline must be set already.
        void draw(Rhi::CommandList& commandList) const;

    private:
        std::unique_ptr<Rhi::Buffer> vertices_;
        std::unique_ptr<Rhi::Buffer> indices_;
        uint32_t indexCount_;
    };

} // Lens::Engine
