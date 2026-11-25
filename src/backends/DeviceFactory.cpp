#include <lens/backends/DeviceFactory.hpp>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <lens/rhi/null/NullDevice.hpp>
#include <lens/rhi/vulkan/VulkanDevice.hpp>

namespace Lens::Backends {

    std::unique_ptr<Rhi::Device> createDevice(Rhi::BackendKind kind, const Rhi::DeviceDesc& desc)
    {
        switch (kind) {
            case Rhi::BackendKind::Vulkan: return Rhi::Vulkan::createVulkanDevice(desc);
            case Rhi::BackendKind::Null: return Rhi::Null::createNullDevice(desc);
        }
        throw std::invalid_argument("Unknown graphics backend");
    }

    Rhi::BackendKind backendFromEnvironment()
    {
        const char* value = std::getenv("LENS_BACKEND");
        if (value == nullptr || std::string(value) == "vulkan") {
            return Rhi::BackendKind::Vulkan;
        }
        if (std::string(value) == "null") {
            return Rhi::BackendKind::Null;
        }
        throw std::invalid_argument(std::string("Unknown LENS_BACKEND: ") + value + " (use vulkan or null)");
    }

} // Lens::Backends
