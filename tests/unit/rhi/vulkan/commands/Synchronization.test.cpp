// Tests of Synchronization: the semaphores and fences that order the frames.
#include <doctest/doctest.h>

#include <stdexcept>
#include "rhi/vulkan/commands/Synchronization.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("every frame has its own semaphore and fence, and every image its own render-finished semaphore")
{
    REQUIRE_GPU(gpu);
    Synchronization sync(gpu->device, 3, 2);
    CHECK(sync.imageAvailable(0) != sync.imageAvailable(1));
    CHECK(sync.inFlightFence(0) != sync.inFlightFence(1));
    CHECK(sync.renderFinished(0) != sync.renderFinished(1));
    CHECK(sync.renderFinished(1) != sync.renderFinished(2));
    CHECK(sync.imageAvailable(0) != VK_NULL_HANDLE);
}

TEST_CASE("fences start signalled, so the first wait does not block, and no image is in flight yet")
{
    REQUIRE_GPU(gpu);
    Synchronization sync(gpu->device, 2, 2);
    CHECK(vkGetFenceStatus(gpu->device.handle(), sync.inFlightFence(0)) == VK_SUCCESS);
    CHECK(vkGetFenceStatus(gpu->device.handle(), sync.inFlightFence(1)) == VK_SUCCESS);
    CHECK(sync.imageInFlight(0) == VK_NULL_HANDLE);
    CHECK(sync.imageInFlight(1) == VK_NULL_HANDLE);

    sync.imageInFlight(1) = sync.inFlightFence(0); // the engine remembers which frame's fence last used an image
    CHECK(sync.imageInFlight(1) == sync.inFlightFence(0));
}

TEST_CASE("an index out of range is refused")
{
    REQUIRE_GPU(gpu);
    Synchronization sync(gpu->device, 2, 2);
    CHECK_THROWS_AS(static_cast<void>(sync.imageAvailable(2)), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(sync.renderFinished(2)), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(sync.inFlightFence(2)), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(sync.imageInFlight(2)), std::out_of_range);
}

TEST_CASE("sizes can differ: more images than frames in flight")
{
    REQUIRE_GPU(gpu);
    CHECK_NOTHROW(Synchronization(gpu->device, 5, 2));
}
