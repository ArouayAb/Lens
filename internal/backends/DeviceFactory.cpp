#include "backends/DeviceFactory.hpp"
#include "util/Log.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include "rhi/null/NullDevice.hpp"
#include "rhi/vulkan/VulkanDevice.hpp"

namespace Lens::Backends {

    std::unique_ptr<Rhi::Device> createDevice(Rhi::BackendKind kind, const Rhi::DeviceDesc& desc)
    {
        LENS_LOG_BEGIN(info, "createDevice", kind, desc);
        switch (kind) {
            case Rhi::BackendKind::Vulkan: LENS_RETURN(info, "createDevice", Rhi::Vulkan::createVulkanDevice(desc));
            case Rhi::BackendKind::Null: LENS_RETURN(info, "createDevice", Rhi::Null::createNullDevice(desc));
        }
        throw std::invalid_argument("Unknown graphics backend");
    }

    Rhi::BackendKind backendFromEnvironment()
    {
        LENS_LOG_BEGIN(debug, "backendFromEnvironment");
        const char* value = std::getenv("LENS_BACKEND");
        if (value == nullptr || std::string(value) == "vulkan") {
            { LENS_LOG_END(debug, "backendFromEnvironment", Rhi::BackendKind::Vulkan); return Rhi::BackendKind::Vulkan; }
        }
        if (std::string(value) == "null") {
            { LENS_LOG_END(debug, "backendFromEnvironment", Rhi::BackendKind::Null); return Rhi::BackendKind::Null; }
        }
        throw std::invalid_argument(std::string("Unknown LENS_BACKEND: ") + value + " (use vulkan or null)");
    }

} // Lens::Backends
