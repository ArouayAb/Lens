// Tests of VkUtils: readable Vulkan results and the check that turns a failure into an exception.
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include "rhi/vulkan/core/VkUtils.hpp"

using namespace Lens::Rhi::Vulkan;

TEST_CASE("results have their names, and a number nobody knows is reported as unknown")
{
    CHECK(std::string(resultName(VK_SUCCESS)) == "VK_SUCCESS");
    CHECK(std::string(resultName(VK_ERROR_DEVICE_LOST)) == "VK_ERROR_DEVICE_LOST");
    CHECK(std::string(resultName(VK_ERROR_OUT_OF_DATE_KHR)) == "VK_ERROR_OUT_OF_DATE_KHR");
    CHECK(std::string(resultName(VK_SUBOPTIMAL_KHR)) == "VK_SUBOPTIMAL_KHR");
    CHECK(std::string(resultName(static_cast<VkResult>(-424242))) == "VK_RESULT_UNKNOWN");
}

TEST_CASE("a successful call passes the check, a failed one names the call, the result and the place")
{
    CHECK_NOTHROW(check(VK_SUCCESS, "vkDoNothing()"));

    try {
        LENS_VK_CHECK(VK_ERROR_INITIALIZATION_FAILED);
        FAIL("the check should have thrown");
    } catch (const std::runtime_error& error) {
        const std::string message = error.what();
        CHECK(message.find("VK_ERROR_INITIALIZATION_FAILED") != std::string::npos); // the call's own text, which is the result here
        CHECK(message.find("failed with") != std::string::npos);
        CHECK(message.find("VkUtils.test.cpp") != std::string::npos);                // the file that made the call
    }
}

TEST_CASE("a result that is not an error but not success either is still a failure for the check")
{
    CHECK_THROWS_AS(check(VK_NOT_READY, "vkGetFenceStatus(...)"), std::runtime_error);
    CHECK_THROWS_AS(check(VK_TIMEOUT, "vkWaitForFences(...)"), std::runtime_error);
}

TEST_CASE("every result Lens knows has its own name, spelled like the Vulkan constant")
{
#define LENS_NAMED(result) CHECK(std::string(resultName(result)) == #result);
    LENS_NAMED(VK_SUCCESS)
    LENS_NAMED(VK_NOT_READY)
    LENS_NAMED(VK_TIMEOUT)
    LENS_NAMED(VK_INCOMPLETE)
    LENS_NAMED(VK_SUBOPTIMAL_KHR)
    LENS_NAMED(VK_ERROR_OUT_OF_HOST_MEMORY)
    LENS_NAMED(VK_ERROR_OUT_OF_DEVICE_MEMORY)
    LENS_NAMED(VK_ERROR_INITIALIZATION_FAILED)
    LENS_NAMED(VK_ERROR_DEVICE_LOST)
    LENS_NAMED(VK_ERROR_MEMORY_MAP_FAILED)
    LENS_NAMED(VK_ERROR_LAYER_NOT_PRESENT)
    LENS_NAMED(VK_ERROR_EXTENSION_NOT_PRESENT)
    LENS_NAMED(VK_ERROR_FEATURE_NOT_PRESENT)
    LENS_NAMED(VK_ERROR_INCOMPATIBLE_DRIVER)
    LENS_NAMED(VK_ERROR_TOO_MANY_OBJECTS)
    LENS_NAMED(VK_ERROR_FORMAT_NOT_SUPPORTED)
    LENS_NAMED(VK_ERROR_SURFACE_LOST_KHR)
    LENS_NAMED(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)
    LENS_NAMED(VK_ERROR_OUT_OF_DATE_KHR)
    LENS_NAMED(VK_ERROR_VALIDATION_FAILED_EXT)
#undef LENS_NAMED
}
