// Tests of CommandBuffers: one command buffer for each frame in flight.
#include <doctest/doctest.h>

#include <stdexcept>
#include "rhi/vulkan/commands/CommandBuffers.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("there is one command buffer for each frame, and begin gives back that one")
{
    REQUIRE_GPU(gpu);
    const CommandBuffers buffers(gpu->device, 3);
    CHECK(buffers.at(0) != buffers.at(1));
    CHECK(buffers.at(1) != buffers.at(2));
    for (uint32_t frame = 0; frame < 3; ++frame) {
        const VkCommandBuffer begun = buffers.begin(frame);
        CHECK(begun == buffers.at(frame));
        buffers.end(frame);
    }
}

TEST_CASE("a command buffer can be recorded again and again")
{
    REQUIRE_GPU(gpu);
    const CommandBuffers buffers(gpu->device, 1);
    for (int round = 0; round < 3; ++round) {
        static_cast<void>(buffers.begin(0));
        buffers.end(0);
    }
    CHECK(buffers.at(0) != VK_NULL_HANDLE);
}

TEST_CASE("a frame that does not exist is refused")
{
    REQUIRE_GPU(gpu);
    const CommandBuffers buffers(gpu->device, 2);
    CHECK_THROWS_AS(static_cast<void>(buffers.at(2)), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(buffers.begin(5)), std::out_of_range);
    CHECK_THROWS_AS(buffers.end(5), std::out_of_range);
}
