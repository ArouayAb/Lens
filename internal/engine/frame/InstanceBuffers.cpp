#include "engine/frame/InstanceBuffers.hpp"

#include <algorithm>
#include <cstddef>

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

    Rhi::InstanceLayout sceneInstanceLayout()
    {
        Rhi::InstanceLayout layout = matrixInstanceLayout();
        layout.stride = sizeof(SceneInstance);
        layout.attributes.push_back({8, Rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(SceneInstance, fade))});
        return layout;
    }

    Rhi::InstanceLayout motionInstanceLayout()
    {
        Rhi::InstanceLayout layout = matrixInstanceLayout();
        layout.stride = sizeof(MotionInstance);
        for (uint32_t column = 0; column < 4; ++column) {
            layout.attributes.push_back({8 + column, Rhi::VertexFormat::Float4, static_cast<uint32_t>(sizeof(Mat4)) + column * static_cast<uint32_t>(sizeof(Vec4))});
        }
        layout.attributes.push_back({12, Rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(MotionInstance, fade))});
        return layout;
    }

    const Rhi::Buffer& InstanceBuffers::upload(uint32_t frame, const void* instances, size_t count)
    {
        Slot& slot = slots_[frame % slots_.size()];
        if (slot.buffer == nullptr || count > slot.capacity) {
            size_t capacity = std::max(slot.capacity, firstCapacity);
            while (capacity < count) capacity *= 2;
            slot.buffer = device_.createBuffer({capacity * stride_, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}, nullptr);
            slot.capacity = capacity;
        }
        if (count > 0) slot.buffer->write(instances, count * stride_);
        return *slot.buffer;
    }

    uint64_t InstanceBuffers::bytes() const
    {
        uint64_t total = 0;
        for (const Slot& slot : slots_) total += slot.buffer != nullptr ? slot.buffer->size() : 0;
        return total;
    }

} // Lens::Internal
