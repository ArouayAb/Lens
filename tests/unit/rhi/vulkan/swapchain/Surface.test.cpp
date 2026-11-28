// Tests of Surface: the part of a window Vulkan can present images to.
#include <doctest/doctest.h>

#include "fixtures/WindowFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a window has a surface")
{
    REQUIRE_WINDOW_GPU(world);
    CHECK(world->surface->handle() != VK_NULL_HANDLE);
}

TEST_CASE("a surface can be made again after the first one was destroyed")
{
    REQUIRE_WINDOW_GPU(world);
    world->device.reset(); // nothing may use the old surface
    world->allocator.reset();
    world->surface.reset();
    const Surface again(world->window->handle(), *world->instance);
    CHECK(again.handle() != VK_NULL_HANDLE);
}
