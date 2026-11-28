#pragma once

#include <lens/app/Settings.hpp>
#include "rhi/Device.hpp"
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    // Asks the graphics device, the window's render target and the window what this machine can do, and writes the answer in the
    // public terms of Capabilities. Pure reading: it changes nothing, and the settings are not looked at (see clampSettings for that).
    //
    // `target` is the render target of the window, or nullptr without a window. `hasWindow` says whether there is a window:
    // window modes exist only then, and Fullscreen is always offered with a window (on macOS it is the system's own full screen,
    // elsewhere the window's exclusive or borderless mode).
    [[nodiscard]] Capabilities probeCapabilities(const Rhi::Device& device, const Rhi::RenderTarget* target, bool hasWindow);

    // The public vsync-mode bits for the rendering interface's bits. The two enums have the same order; the mapping is written out anyway,
    // so a change in one of them cannot silently change the meaning.
    [[nodiscard]] uint32_t vsyncModesFromRhi(uint32_t rhiModes);

} // Lens::Internal
