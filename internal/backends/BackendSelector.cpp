#include "backends/BackendSelector.hpp"
#include "util/Log.hpp"

#include <exception>
#include <iostream>
#include "backends/DeviceFactory.hpp"

namespace Lens::Backends {

    BackendChoice selectBackend(Backend requested, const Rhi::DeviceDesc& desc)
    {
        LENS_LOG_BEGIN(info, "selectBackend", requested, desc);
        switch (requested) {
            case Backend::Null: LENS_RETURN(info, "selectBackend", BackendChoice{createDevice(Rhi::BackendKind::Null, desc), Backend::Null});
            case Backend::Vulkan: LENS_RETURN(info, "selectBackend", BackendChoice{createDevice(Rhi::BackendKind::Vulkan, desc), Backend::Vulkan});
            case Backend::Auto: break;
        }
        try {
            LENS_RETURN(info, "selectBackend", BackendChoice{createDevice(Rhi::BackendKind::Vulkan, desc), Backend::Vulkan});
        } catch (const std::exception& error) {
            std::clog << "Lens: Vulkan is not available (" << error.what() << "); drawing is disabled (null backend)\n";
        }
        LENS_RETURN(info, "selectBackend", BackendChoice{createDevice(Rhi::BackendKind::Null, desc), Backend::Null});
    }

} // Lens::Backends
