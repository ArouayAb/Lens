// Tests of Allocator: the wrapper around the Vulkan Memory Allocator.
#include <doctest/doctest.h>

#include "fixtures/VulkanFixture.hpp"

using namespace LensTest;

TEST_CASE("an allocator is made for a device and has a handle")
{
    REQUIRE_GPU(gpu);
    CHECK(gpu->allocator.handle() != nullptr);
}
