#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/common/Geometry.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/Buffer.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <memory>

namespace Lens::Rhi::Vulkan {

    // A mesh on the GPU: one buffer of vertices and one of indices.
    class Mesh : Immovable {
    public:
        Mesh(const Allocator& allocator, const Device& device, const MeshData& data);

        [[nodiscard]] uint32_t indexCount() const noexcept { return indexCount_; }

        // Binds the buffers and draws all triangles. A graphics pipeline must be bound already.
        void draw(VkCommandBuffer commandBuffer) const;

    private:
        std::unique_ptr<Buffer> vertices_;
        std::unique_ptr<Buffer> indices_;
        uint32_t indexCount_;
    };

} // Lens::Rhi::Vulkan
