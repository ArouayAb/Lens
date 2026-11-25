// Tests of CommandList: the interface that records the commands of a frame, and the clear colours it is given.
#include <doctest/doctest.h>

#include <type_traits>
#include "rhi/CommandList.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens::Rhi;

TEST_CASE("a pass clears to opaque black and the far plane unless told otherwise")
{
    const RenderingDesc desc;
    CHECK(desc.clearColor == std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f});
    CHECK(desc.clearDepth == 1.0f);
}

TEST_CASE("a command list cannot be copied or moved: it belongs to its target")
{
    CHECK_FALSE(std::is_copy_constructible_v<CommandList>);
    CHECK_FALSE(std::is_move_constructible_v<CommandList>);
    CHECK(std::has_virtual_destructor_v<CommandList>);
}

TEST_CASE("the order of calls the interface asks for is accepted: regions around a pass, state, then draws")
{
    Null::NullDevice device;
    const auto target = device.createOffscreenTarget({8, 8});
    const auto layout = device.createBindGroupLayout({});
    PipelineDesc pipelineDesc;
    pipelineDesc.shader = "mesh";
    pipelineDesc.bindGroupLayouts = {layout.get()};
    const auto pipeline = device.createPipeline(pipelineDesc);
    const auto vertices = device.createBuffer({64, BufferUsage::Vertex, MemoryKind::GpuOnly}, nullptr);
    const auto indices = device.createBuffer({12, BufferUsage::Index, MemoryKind::GpuOnly}, nullptr);

    CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRegion("Frame");
    commands->beginRendering({});
    commands->setPipeline(*pipeline);
    commands->setVertexBuffer(*vertices);
    commands->setIndexBuffer(*indices);
    commands->drawIndexed(3);
    commands->draw(6);
    commands->endRendering();
    commands->endRegion();
    target->endFrame();

    CHECK(device.stats().draws == 2);          // both kinds of draw are draws
    CHECK(device.stats().indices == 3);
    CHECK(device.stats().unindexedDraws == 1);
    CHECK(device.stats().vertices == 6);
}
