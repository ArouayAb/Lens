#pragma once

// The Vulkan implementation of the rendering interface, headless, for tests of the classes behind it. Skips where there is no GPU.

#include <memory>
#include "rhi/vulkan/backend/VulkanDevice.hpp"

namespace LensTest {

    inline std::unique_ptr<Lens::Rhi::Device> makeVulkanDevice()
    {
        try {
            return Lens::Rhi::Vulkan::createVulkanDevice({nullptr, true});
        } catch (const std::exception&) {
            return nullptr;
        }
    }

} // namespace LensTest

#define REQUIRE_VULKAN_DEVICE(name)                                    \
    auto name = ::LensTest::makeVulkanDevice();                        \
    if (!(name)) {                                                     \
        MESSAGE("No usable Vulkan GPU, test skipped");                 \
        return;                                                        \
    }
