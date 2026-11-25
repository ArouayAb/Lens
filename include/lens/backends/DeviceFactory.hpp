#pragma once

#include <lens/rhi/Device.hpp>
#include <lens/rhi/Types.hpp>
#include <memory>

namespace Lens::Backends {

    // Creates the graphics device of the chosen backend. This library is the only one that links every backend,
    // so the engine itself never depends on a particular graphics API.
    [[nodiscard]] std::unique_ptr<Rhi::Device> createDevice(Rhi::BackendKind kind, const Rhi::DeviceDesc& desc);

    // Reads LENS_BACKEND ("vulkan" or "null"); Vulkan when unset.
    [[nodiscard]] Rhi::BackendKind backendFromEnvironment();

} // Lens::Backends
