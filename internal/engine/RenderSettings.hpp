#pragma once

#include <cstdint>
#include <lens/Settings.hpp>
#include "engine/ToneMapping.hpp"

namespace Lens::Internal {

    // How the renderer draws, as the settings say (see GraphicsSettings). One struct, set in one call: a new setting is added here and read where it is used.
    struct RenderSettings {
        uint32_t samples{1};                      // anti-aliasing: 1, 2, 4 or 8 samples per pixel
        float exposureStops{0.0f};                // in stops: +1 doubles the light
        ToneMapper toneMapper{ToneMapper::Aces};  // how the HDR image is turned into the picture (see ToneMapping.hpp)
        bool hdr{true};                           // off: the scene is drawn into an 8-bit image, and the exposure and the tone mapper have no effect
        ShadowQuality shadows{ShadowQuality::Off};
        bool environmentLighting{true};           // off: the scene's environment, if it has one, is ignored (the ambient light lights things)
        friend bool operator==(const RenderSettings&, const RenderSettings&) = default;
    };

    // The renderer's settings for the graphics settings of the engine.
    [[nodiscard]] inline RenderSettings renderSettingsFrom(const GraphicsSettings& graphics)
    {
        return {static_cast<uint32_t>(graphics.msaa), graphics.exposure, graphics.toneMapper, graphics.hdr, graphics.shadows, graphics.environment};
    }

} // Lens::Internal
