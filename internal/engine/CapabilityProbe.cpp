#include "engine/CapabilityProbe.hpp"
#include "util/Log.hpp"

#include <algorithm>

namespace Lens::Internal {

    uint32_t vsyncModesFromRhi(uint32_t rhiModes)
    {
        LENS_LOG_BEGIN(debug, "vsyncModesFromRhi", rhiModes);
        uint32_t modes = 0;
        if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::Off)) modes |= 1u << static_cast<uint32_t>(VsyncMode::Off);
        if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::On)) modes |= 1u << static_cast<uint32_t>(VsyncMode::On);
        if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::LowLatency)) modes |= 1u << static_cast<uint32_t>(VsyncMode::LowLatency);
        LENS_RETURN(debug, "vsyncModesFromRhi", modes);
    }

    Capabilities probeCapabilities(const Rhi::Device& device, const Rhi::RenderTarget* target, bool hasWindow)
    {
        LENS_LOG_BEGIN(info, "probeCapabilities", device.name(), target, hasWindow);
        Capabilities capabilities;
        capabilities.maxAnisotropy = std::max(device.maxAnisotropy(), 1.0f);
        capabilities.msaaSamples = device.sampleCounts();
        capabilities.vsyncModes = target != nullptr ? vsyncModesFromRhi(target->supportedVsyncModes())
                                                    : (1u << static_cast<uint32_t>(VsyncMode::On));
        // Fullscreen is exclusive fullscreen elsewhere. On macOS that would switch the display to a lower, non-Retina mode that the system
        // stretches to the panel, which blurs everything, so the window uses the system's own full screen there (see MacFullscreen).
        capabilities.windowModes = hasWindow ? ((1u << static_cast<uint32_t>(WindowMode::Windowed)) |
                                                (1u << static_cast<uint32_t>(WindowMode::Borderless)) |
                                                (1u << static_cast<uint32_t>(WindowMode::Fullscreen)))
                                             : 0u;
        LENS_RETURN(info, "probeCapabilities", capabilities);
    }

} // Lens::Internal
