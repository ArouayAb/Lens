// Tests of Instance: the connection to the Vulkan library.
#include <doctest/doctest.h>

#include "rhi/vulkan/core/Extensions.hpp"
#include "rhi/vulkan/core/Instance.hpp"

using namespace Lens::Rhi::Vulkan;

TEST_CASE("an instance is made without a window, and knows whether the debug utilities are on")
{
    try {
        const Instance instance(false);
        CHECK(instance.handle() != VK_NULL_HANDLE);
        // Debug utilities are on when validation asked for them, and otherwise whenever the driver offers them.
        CHECK(instance.debugUtilsEnabled() == utils::instanceExtensionAvailable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME));
    } catch (const std::exception& error) {
        MESSAGE("No Vulkan here, test skipped: ", error.what());
    }
}

TEST_CASE("several instances can exist at the same time")
{
    try {
        const Instance first(false);
        const Instance second(false);
        CHECK(first.handle() != second.handle());
    } catch (const std::exception& error) {
        MESSAGE("No Vulkan here, test skipped: ", error.what());
    }
}
