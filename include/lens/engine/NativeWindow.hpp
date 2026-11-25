#pragma once

#include <lens/platform/Window.hpp>
#include <lens/rhi/Device.hpp>

namespace Lens::Engine {

    // Describes a platform window to the rendering layer. This is the only place that knows both sides.
    // The window must outlive everything that uses the returned description.
    [[nodiscard]] inline Rhi::NativeWindow makeNativeWindow(Platform::Window& window)
    {
        return Rhi::NativeWindow{
            window.handle(),
            [&window]() {
                const auto [width, height] = window.framebufferSize();
                return Rhi::Extent{static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
            },
        };
    }

} // Lens::Engine
