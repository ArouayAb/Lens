#include "engine/InstanceBuffers.hpp"

#include <algorithm>

namespace Lens::Internal {

    Rhi::InstanceLayout matrixInstanceLayout()
    {
        Rhi::InstanceLayout layout;
        layout.stride = sizeof(Mat4);
        for (uint32_t column = 0; column < 4; ++column) {
            layout.attributes.push_back({4 + column, Rhi::VertexFormat::Float4, column * static_cast<uint32_t>(sizeof(Vec4))});
        }
        return layout;
    }

    const Rhi::Buffer& InstanceBuffers::upload(uint32_t frame, const Mat4* matrices, size_t count)
    {
        Slot& slot = slots_[frame % slots_.size()];
        if (slot.buffer == nullptr || count > slot.capacity) {
            size_t capacity = std::max(slot.capacity, firstCapacity);
            while (capacity < count) capacity *= 2;
            slot.buffer = device_.createBuffer({capacity * sizeof(Mat4), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}, nullptr);
            slot.capacity = capacity;
        }
        if (count > 0) slot.buffer->write(matrices, count * sizeof(Mat4));
        return *slot.buffer;
    }

    uint64_t InstanceBuffers::bytes() const
    {
        uint64_t total = 0;
        for (const Slot& slot : slots_) total += slot.buffer != nullptr ? slot.buffer->size() : 0;
        return total;
    }

} // Lens::Internal
