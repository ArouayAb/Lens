// Tests of Mesh: the vertex and index buffers of one shape on the GPU.
#include <doctest/doctest.h>

#include <lens/core/Shapes.hpp>
#include "engine/Mesh.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a mesh uploads its vertices and indices, and knows its size")
{
    Rhi::Null::NullDevice device;
    const MeshData cube = makeCube();
    const Rhi::Null::NullStats before = device.stats();

    const Mesh mesh(device, cube);
    CHECK(device.stats().buffers == before.buffers + 2); // one for the vertices, one for the indices
    CHECK(mesh.indexCount() == cube.indices.size());
    CHECK(mesh.bytes() == cube.vertices.size() * sizeof(Vertex) + cube.indices.size() * sizeof(uint32_t));
}

TEST_CASE("a mesh draws all its triangles with one indexed draw call")
{
    Rhi::Null::NullDevice device;
    const std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({64, 64});
    const Mesh mesh(device, makeCube());

    const auto layout = device.createBindGroupLayout({});
    Rhi::PipelineDesc desc;
    desc.shader = "mesh";
    desc.colorFormat = target->colorFormat();
    desc.depthFormat = target->depthFormat();
    desc.bindGroupLayouts = {layout.get()};
    const auto pipeline = device.createPipeline(desc);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});
    commands->setPipeline(*pipeline);
    mesh.draw(*commands);
    commands->endRendering();
    target->endFrame();

    CHECK(device.stats().draws == 1);
    CHECK(device.stats().indices == 36);
}

TEST_CASE("the mesh buffers go away with the mesh")
{
    Rhi::Null::NullDevice device;
    const size_t before = device.memoryUsage().used;
    {
        const Mesh mesh(device, makeCube());
        CHECK(device.memoryUsage().used > before);
    }
    CHECK(device.memoryUsage().used == before);
}
