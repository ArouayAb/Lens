#include "backends/BackendSelector.hpp"
#include "util/diagnostics/Log.hpp"

#include <exception>
#include <iostream>
#include "backends/DeviceFactory.hpp"

namespace Lens::Backends {

    BackendChoice selectBackend(Backend requested, const Rhi::DeviceDesc& desc)
    {
        switch (requested) {
            case Backend::Null: return BackendChoice{createDevice(Rhi::BackendKind::Null, desc), Backend::Null};
            case Backend::Vulkan: return BackendChoice{createDevice(Rhi::BackendKind::Vulkan, desc), Backend::Vulkan};
            case Backend::Auto: break;
        }
        try {
            return BackendChoice{createDevice(Rhi::BackendKind::Vulkan, desc), Backend::Vulkan};
        } catch (const std::exception& error) {
            std::clog << "Lens: Vulkan is not available (" << error.what() << "); drawing is disabled (null backend)\n";
            LENS_LOG(warn, "Vulkan is not available ({}); using the null backend", error.what());
        }
        return BackendChoice{createDevice(Rhi::BackendKind::Null, desc), Backend::Null};
    }

} // Lens::Backends
