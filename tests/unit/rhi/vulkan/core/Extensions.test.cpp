// Tests of Extensions: which extensions Lens asks Vulkan for, and checks they are there.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstring>
#include <GLFW/glfw3.h>
#include "rhi/vulkan/core/Extensions.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

namespace {

    bool contains(const std::vector<const char*>& names, const char* wanted)
    {
        return std::any_of(names.begin(), names.end(), [&](const char* name) { return std::strcmp(name, wanted) == 0; });
    }

} // namespace

TEST_CASE("a window needs the surface extensions, a headless engine does not")
{
    const auto headless = utils::getRequiredInstanceExtensions(false);
    CHECK_FALSE(contains(headless, VK_KHR_SURFACE_EXTENSION_NAME));

    if (glfwInit() != GLFW_TRUE || !glfwVulkanSupported()) {
        MESSAGE("GLFW has no Vulkan here, the window part is skipped");
        return;
    }
    const auto windowed = utils::getRequiredInstanceExtensions(true);
    CHECK(contains(windowed, VK_KHR_SURFACE_EXTENSION_NAME));
    CHECK(windowed.size() > headless.size());
    glfwTerminate();
}

TEST_CASE("debug utilities are asked for in debug builds, and the portability extension on macOS, each only once")
{
    const auto extensions = utils::getRequiredInstanceExtensions(false);
#ifndef NDEBUG
    CHECK(contains(extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME));
#endif
#ifdef __APPLE__
    CHECK(contains(extensions, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME));
#endif
    for (const char* name : extensions) {
        CHECK(std::count_if(extensions.begin(), extensions.end(), [&](const char* other) { return std::strcmp(other, name) == 0; }) == 1);
    }
}

TEST_CASE("an instance extension is available or not, and a made-up one never is")
{
    CHECK_FALSE(utils::instanceExtensionAvailable("VK_LENS_not_a_real_extension"));
    CHECK(utils::instanceExtensionAvailable(VK_KHR_SURFACE_EXTENSION_NAME) == utils::instanceExtensionAvailable("VK_KHR_surface"));
}

TEST_CASE("asking for an instance extension that is not there is an error that names it")
{
    CHECK_THROWS_WITH_AS(utils::checkInstanceExtensions({"VK_LENS_not_a_real_extension"}), doctest::Contains("VK_LENS_not_a_real_extension"), std::runtime_error);
    CHECK_NOTHROW(utils::checkInstanceExtensions({}));
}

TEST_CASE("the GPU supports what a device needs, with and without a window")
{
    REQUIRE_GPU(gpu);
    CHECK(utils::supportsDeviceExtensions(gpu->device.physical(), false));
    // The swapchain extension is what a window needs; a GPU that is suitable for headless use may or may not have it, but must answer.
    CHECK_NOTHROW(static_cast<void>(utils::supportsDeviceExtensions(gpu->device.physical(), true)));
    CHECK(std::strcmp(utils::deviceExtensions[0], VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0);
}
