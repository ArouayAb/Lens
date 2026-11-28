#pragma once

#include <lens/app/Engine.hpp>
#include <memory>
#include "rhi/Device.hpp"

namespace Lens::Backends {

    // The graphics device that was made, and which backend it belongs to (never Auto).
    struct BackendChoice {
        std::unique_ptr<Rhi::Device> device;
        Backend backend{Backend::Null};
    };

    // Turns the backend the game asked for into a device. Vulkan and Null make exactly that device (and throw if it cannot be made);
    // Auto tries Vulkan and, if that fails, writes one line to std::clog and falls back to the null backend, which draws nothing.
    // This is the only place that decides which backend is used; it does not know what the device is used for.
    [[nodiscard]] BackendChoice selectBackend(Backend requested, const Rhi::DeviceDesc& desc);

} // Lens::Backends
