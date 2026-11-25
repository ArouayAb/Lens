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

TEST_CASE("a mesh knows the box around its vertices")
{
    Rhi::Null::NullDevice device;
    const Mesh cube(device, makeCube());
    CHECK(cube.boundsMin().x == doctest::Approx(-0.5f));
    CHECK(cube.boundsMax().y == doctest::Approx(0.5f));

    MeshData slab;
    slab.vertices = {{{-1.0f, 2.0f, 3.0f}, {0, 1, 0}, {0, 0}}, {{4.0f, -5.0f, 0.5f}, {0, 1, 0}, {1, 0}}, {{0.0f, 0.0f, 9.0f}, {0, 1, 0}, {0, 1}}};
    slab.indices = {0, 1, 2};
    const Mesh mesh(device, slab);
    CHECK(mesh.boundsMin().x == -1.0f);
    CHECK(mesh.boundsMin().y == -5.0f);
    CHECK(mesh.boundsMin().z == 0.5f);
    CHECK(mesh.boundsMax().x == 4.0f);
    CHECK(mesh.boundsMax().y == 2.0f);
    CHECK(mesh.boundsMax().z == 9.0f);

    const Mesh empty(device, MeshData{});
    CHECK(empty.boundsMin() == Vec3{});
    CHECK(empty.boundsMax() == Vec3{});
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
