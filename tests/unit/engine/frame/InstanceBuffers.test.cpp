// Tests of InstanceBuffers: the per-instance data of a pass, in a buffer for each frame in flight that grows when it must.
#include <doctest/doctest.h>

#include <vector>
#include "engine/frame/InstanceBuffers.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    std::vector<Mat4> matrices(size_t count)
    {
        std::vector<Mat4> result(count);
        for (size_t i = 0; i < count; ++i) result[i] = Mat4::translation({static_cast<float>(i), 0.0f, 0.0f});
        return result;
    }

} // namespace

TEST_CASE("the instance layout is a matrix: four columns of four numbers at the shader inputs 4 to 7, 64 bytes an instance")
{
    const Rhi::InstanceLayout layout = matrixInstanceLayout();
    CHECK(layout.stride == 64);
    REQUIRE(layout.attributes.size() == 4);
    for (uint32_t column = 0; column < 4; ++column) {
        CHECK(layout.attributes[column].location == 4 + column);
        CHECK(layout.attributes[column].format == Rhi::VertexFormat::Float4);
        CHECK(layout.attributes[column].offset == column * 16);
    }
}

TEST_CASE("the scene instance layout is the matrix and the fade: inputs 4 to 8, 80 bytes an instance, and a plain instance is fully shown")
{
    const Rhi::InstanceLayout layout = sceneInstanceLayout();
    CHECK(layout.stride == 80);
    REQUIRE(layout.attributes.size() == 5);
    for (uint32_t i = 0; i < 5; ++i) {
        CHECK(layout.attributes[i].location == 4 + i);
        CHECK(layout.attributes[i].format == Rhi::VertexFormat::Float4);
        CHECK(layout.attributes[i].offset == i * 16);
    }
    CHECK(SceneInstance{}.fade.x == 1.0f);
}

TEST_CASE("the motion instance layout is the matrix, the matrix of the last frame and the fade: inputs 4 to 12, 144 bytes an instance")
{
    const Rhi::InstanceLayout layout = motionInstanceLayout();
    CHECK(layout.stride == 144);
    REQUIRE(layout.attributes.size() == 9);
    for (uint32_t i = 0; i < 9; ++i) {
        CHECK(layout.attributes[i].location == 4 + i);
        CHECK(layout.attributes[i].format == Rhi::VertexFormat::Float4);
        CHECK(layout.attributes[i].offset == i * 16);
    }
    CHECK(offsetof(MotionInstance, previous) == 64);
    CHECK(offsetof(MotionInstance, fade) == 128);
    CHECK(MotionInstance{}.fade.x == 1.0f);
}

TEST_CASE("the two levels of a cross-fade take the pixels between them: the one fading in the noise under the weight, the one fading out the rest")
{
    for (const float w : {0.0f, 0.25f, 0.5f, 1.0f}) {
        CHECK(fadeIn(w) == w);
        CHECK(fadeOut(w) == -w);
    }
}

TEST_CASE("a buffer is made at the first use, big enough for what is written, and written to")
{
    Rhi::Null::NullDevice device;
    InstanceBuffers buffers(device, 2);
    CHECK(buffers.capacity(0) == 0);
    CHECK(buffers.bytes() == 0);

    const std::vector<Mat4> data = matrices(10);
    const Rhi::Buffer& buffer = buffers.upload(0, data.data(), data.size());
    CHECK(buffers.capacity(0) >= 10);
    CHECK(buffer.size() == buffers.capacity(0) * sizeof(Mat4));
    CHECK(buffers.capacity(1) == 0); // the other frame has none yet
}

TEST_CASE("each frame in flight has a buffer of its own")
{
    Rhi::Null::NullDevice device;
    InstanceBuffers buffers(device, 3);
    const std::vector<Mat4> data = matrices(4);
    const Rhi::Buffer* first = &buffers.upload(0, data.data(), data.size());
    const Rhi::Buffer* second = &buffers.upload(1, data.data(), data.size());
    const Rhi::Buffer* third = &buffers.upload(2, data.data(), data.size());
    CHECK(first != second);
    CHECK(second != third);
    CHECK(&buffers.upload(0, data.data(), data.size()) == first); // the same buffer again for the same frame, when it is big enough
    CHECK(&buffers.upload(3, data.data(), data.size()) == first); // frames count round
}

TEST_CASE("a buffer that is too small is made again, twice as big as it needs to be doubled to, and one that is big enough is kept")
{
    Rhi::Null::NullDevice device;
    InstanceBuffers buffers(device, 1);
    std::vector<Mat4> data = matrices(100);
    buffers.upload(0, data.data(), data.size());
    const size_t first = buffers.capacity(0);
    CHECK(first >= 100);
    const size_t created = device.stats().buffers;

    buffers.upload(0, data.data(), 50); // fewer: the same buffer
    CHECK(buffers.capacity(0) == first);
    CHECK(device.stats().buffers == created);

    data = matrices(first + 1);
    buffers.upload(0, data.data(), data.size()); // one more than it holds
    CHECK(buffers.capacity(0) >= first + 1);
    CHECK(buffers.capacity(0) == first * 2); // doubled
    CHECK(device.stats().buffers == created + 1);

    data = matrices(10000);
    buffers.upload(0, data.data(), data.size());
    CHECK(buffers.capacity(0) >= 10000);
    CHECK(buffers.capacity(0) % first == 0); // a whole number of doublings
}

TEST_CASE("a frame with nothing to draw still has a buffer, so that a draw that follows can bind one")
{
    Rhi::Null::NullDevice device;
    InstanceBuffers buffers(device, 1);
    const Rhi::Buffer& buffer = buffers.upload(0, static_cast<const Mat4*>(nullptr), 0);
    CHECK(buffer.size() > 0);
}

TEST_CASE("the memory of all the buffers is counted")
{
    Rhi::Null::NullDevice device;
    InstanceBuffers buffers(device, 2);
    const std::vector<Mat4> data = matrices(5);
    buffers.upload(0, data.data(), data.size());
    const uint64_t one = buffers.bytes();
    CHECK(one > 0);
    buffers.upload(1, data.data(), data.size());
    CHECK(buffers.bytes() == one * 2);
}
