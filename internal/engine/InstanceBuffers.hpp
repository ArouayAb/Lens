#pragma once

#include <lens/core/Math.hpp>
#include <memory>
#include <vector>
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What the per-instance data of the mesh pipelines looks like: one 4x4 matrix (the model matrix, or in the shadow pass the light's matrix times it) as four columns of four numbers, at the shader
    // inputs 4 to 7 (they follow the four of the vertex: position, normal, uv, tangent). Must match mesh.vert and shadow.vert.
    [[nodiscard]] Rhi::InstanceLayout matrixInstanceLayout();

    // What a thing of the scene looks like (the picture and the depth pass): the model matrix as above (inputs 4 to 7) and its fade (input 8: see `fadeOf`). Must match mesh.vert and aonormal.vert.
    [[nodiscard]] Rhi::InstanceLayout sceneInstanceLayout();

    // What a thing that is drawn with its motion looks like: the model matrix as above (inputs 4 to 7), the one it had in the last frame (inputs 8 to 11) and its fade (input 12). Must match aovelocity.vert.
    [[nodiscard]] Rhi::InstanceLayout motionInstanceLayout();

    // The fade of an instance, for the cross-fade between two levels of detail: how it is dithered away. 1 draws every pixel of it (the usual); `w` between 0 and 1 draws the pixels whose noise is under w
    // (the level that is fading in); `-w` draws the others (the level that is fading out, with the weight of the one fading in), so the two together fill every pixel once. Read by `ditherKeep` in the shaders.
    [[nodiscard]] constexpr float fadeIn(float weight) noexcept { return weight; }
    [[nodiscard]] constexpr float fadeOut(float weight) noexcept { return -weight; }

    struct SceneInstance {
        Mat4 model;
        Vec4 fade{1.0f, 0.0f, 0.0f, 0.0f}; // x: the fade; the rest is padding so that the fade is one input of four numbers
    };
    static_assert(sizeof(SceneInstance) == 80, "the scene instance layout says 80 bytes");

    struct MotionInstance {
        Mat4 model;
        Mat4 previous; // the model matrix of the last frame, or the same one for a thing that was not drawn then
        Vec4 fade{1.0f, 0.0f, 0.0f, 0.0f};
    };
    static_assert(sizeof(MotionInstance) == 144, "the motion instance layout says 144 bytes");

    static_assert(sizeof(Mat4) == 64, "an instance is a matrix of 16 floats: the instance layout says 64 bytes");

    // The instance data of a pass, for each frame in flight: a vertex buffer the CPU writes every frame, that grows when a frame needs more than it holds. One buffer for each frame in flight,
    // because the GPU may still be reading the one of the frame before while the next is written.
    class InstanceBuffers {
    public:
        // `stride` is the size of one instance in bytes (a matrix, by default).
        InstanceBuffers(Rhi::Device& device, uint32_t framesInFlight, size_t stride = sizeof(Mat4)) : device_(device), stride_(stride), slots_(framesInFlight > 0 ? framesInFlight : 1) {}

        // Writes `count` matrices into the buffer of `frame` and returns it. The buffer grows (twice, at a time, and at least to the first size) when it is too small, which makes it again and
        // so allocates; a scene that does not grow does it once. With a count of 0 the buffer still exists, so that a draw that follows always has one to bind. The previous use of this frame's
        // buffer has finished by the time the frame is started again (the target waits for it), which is what makes it safe to replace.
        const Rhi::Buffer& upload(uint32_t frame, const Mat4* matrices, size_t count) { return upload(frame, static_cast<const void*>(matrices), count); }
        // The same for instances of any kind that are `stride` bytes each (what the buffers were made for).
        const Rhi::Buffer& upload(uint32_t frame, const void* instances, size_t count);

        // How many matrices the buffer of a frame can hold now (0 before its first use).
        [[nodiscard]] size_t capacity(uint32_t frame) const { return slots_[frame % slots_.size()].capacity; }

        // The memory of all the buffers together.
        [[nodiscard]] uint64_t bytes() const;

    private:
        struct Slot {
            std::unique_ptr<Rhi::Buffer> buffer;
            size_t capacity{0};
        };

        static constexpr size_t firstCapacity = 256;

        Rhi::Device& device_;
        size_t stride_;
        std::vector<Slot> slots_;
    };

} // Lens::Internal
