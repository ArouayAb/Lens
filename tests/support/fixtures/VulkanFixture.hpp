#pragma once

// A real Vulkan instance, GPU and allocator for tests of the Vulkan wrappers, made without a window. Tests that use it skip themselves
// where there is no usable GPU.

#include <memory>
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/core/Instance.hpp"

namespace LensTest {

    struct GpuContext {
        Lens::Rhi::Vulkan::Instance instance{false};
        Lens::Rhi::Vulkan::Device device{instance};
        Lens::Rhi::Vulkan::Allocator allocator{instance, device};
    };

    // Nothing (null) where Vulkan or a suitable GPU is not there.
    inline std::unique_ptr<GpuContext> makeGpuContext()
    {
        try {
            return std::make_unique<GpuContext>();
        } catch (const std::exception&) {
            return nullptr;
        }
    }

} // namespace LensTest

#define REQUIRE_GPU(name)                                              \
    auto name = ::LensTest::makeGpuContext();                          \
    if (!(name)) {                                                     \
        MESSAGE("No usable Vulkan GPU, test skipped");                 \
        return;                                                        \
    }
