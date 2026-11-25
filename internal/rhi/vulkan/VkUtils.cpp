#include "rhi/vulkan/VkUtils.hpp"
#include "util/Log.hpp"

#include <filesystem>
#include <stdexcept>
#include <string>

namespace Lens::Rhi::Vulkan {

    const char* resultName(VkResult result) noexcept
    {
        switch (result) {
#define LENS_RESULT_CASE(name) case name: return #name;
            LENS_RESULT_CASE(VK_SUCCESS)
            LENS_RESULT_CASE(VK_NOT_READY)
            LENS_RESULT_CASE(VK_TIMEOUT)
            LENS_RESULT_CASE(VK_INCOMPLETE)
            LENS_RESULT_CASE(VK_SUBOPTIMAL_KHR)
            LENS_RESULT_CASE(VK_ERROR_OUT_OF_HOST_MEMORY)
            LENS_RESULT_CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY)
            LENS_RESULT_CASE(VK_ERROR_INITIALIZATION_FAILED)
            LENS_RESULT_CASE(VK_ERROR_DEVICE_LOST)
            LENS_RESULT_CASE(VK_ERROR_MEMORY_MAP_FAILED)
            LENS_RESULT_CASE(VK_ERROR_LAYER_NOT_PRESENT)
            LENS_RESULT_CASE(VK_ERROR_EXTENSION_NOT_PRESENT)
            LENS_RESULT_CASE(VK_ERROR_FEATURE_NOT_PRESENT)
            LENS_RESULT_CASE(VK_ERROR_INCOMPATIBLE_DRIVER)
            LENS_RESULT_CASE(VK_ERROR_TOO_MANY_OBJECTS)
            LENS_RESULT_CASE(VK_ERROR_FORMAT_NOT_SUPPORTED)
            LENS_RESULT_CASE(VK_ERROR_SURFACE_LOST_KHR)
            LENS_RESULT_CASE(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)
            LENS_RESULT_CASE(VK_ERROR_OUT_OF_DATE_KHR)
            LENS_RESULT_CASE(VK_ERROR_VALIDATION_FAILED_EXT)
#undef LENS_RESULT_CASE
            default: return "VK_RESULT_UNKNOWN";
        }
    }

    void check(VkResult result, const char* expression, std::source_location where)
    {
        LENS_LOG_BEGIN(trace, "check", result, expression, where);
        if (result == VK_SUCCESS) {
            LENS_RETURN_VOID(trace, "check");
        }
        const std::string file = std::filesystem::path(where.file_name()).filename().string();
        throw std::runtime_error(
                std::string(expression) + " failed with " + resultName(result) +
                " (" + file + ":" + std::to_string(where.line()) + ")");
    }

} // Lens::Rhi::Vulkan
