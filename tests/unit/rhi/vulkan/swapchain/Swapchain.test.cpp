// Tests of Swapchain: the queue of images shown on the window.
#include <doctest/doctest.h>

#include "rhi/vulkan/swapchain/Swapchain.hpp"
#include "fixtures/WindowFixture.hpp"

using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a swapchain has at least two images, a format and the size of the window")
{
    REQUIRE_WINDOW_GPU(world);
    const Swapchain swapchain(*world->surface, *world->device, {320, 200}, VsyncMode::On);
    CHECK(swapchain.handle() != VK_NULL_HANDLE);
    CHECK(swapchain.imageCount() >= 2);
    CHECK(swapchain.images().size() == swapchain.imageCount());
    CHECK(swapchain.format() != VK_FORMAT_UNDEFINED);
    CHECK(swapchain.extent().width > 0);
    CHECK(swapchain.extent().height > 0);
}

TEST_CASE("a swapchain can replace an old one, which is what a resize does")
{
    REQUIRE_WINDOW_GPU(world);
    const Swapchain first(*world->surface, *world->device, {320, 200}, VsyncMode::On);
    const Swapchain second(*world->surface, *world->device, {400, 300}, VsyncMode::On, first.handle());
    CHECK(second.handle() != VK_NULL_HANDLE);
    CHECK(second.handle() != first.handle());
}

TEST_CASE("every pacing mode can be asked for, and a mode the surface lacks becomes the one every surface has")
{
    REQUIRE_WINDOW_GPU(world);
    for (const VsyncMode mode : {VsyncMode::Off, VsyncMode::On, VsyncMode::LowLatency}) {
        CHECK_NOTHROW(Swapchain(*world->surface, *world->device, {320, 200}, mode));
    }
}

TEST_CASE("the modes a surface offers follow its present modes: On always, Off with immediate, low latency with mailbox")
{
    CHECK(Swapchain::supportedVsyncModes({VK_PRESENT_MODE_FIFO_KHR}) == vsyncBit(VsyncMode::On));
    CHECK(Swapchain::supportedVsyncModes({}) == vsyncBit(VsyncMode::On)); // nothing listed: still On
    CHECK(Swapchain::supportedVsyncModes({VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) == (vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::Off)));
    CHECK(Swapchain::supportedVsyncModes({VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR}) == (vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::LowLatency)));
    CHECK(Swapchain::supportedVsyncModes({VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR}) ==
          (vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::Off) | vsyncBit(VsyncMode::LowLatency)));
}
