#pragma once

#include <cstdint>
#include <lens/app/Settings.hpp>
#include "engine/frame/ToneMapping.hpp"

namespace Lens::Internal {

    // How the renderer draws, as the settings say (see GraphicsSettings). One struct, set in one call: a new setting is added here and read where it is used.
    struct RenderSettings {
        uint32_t samples{1};                      // anti-aliasing: 1, 2, 4 or 8 samples per pixel
        float exposureStops{0.0f};                // in stops: +1 doubles the light
        ToneMapper toneMapper{ToneMapper::Aces};  // how the HDR image is turned into the picture (see ToneMapping.hpp)
        bool hdr{true};                           // off: the scene is drawn into an 8-bit image, and the exposure and the tone mapper have no effect
        ShadowQuality shadows{ShadowQuality::Off};
        uint32_t shadowCascades{3};               // the slices of the camera's view that the sun's shadow is cut into
        float shadowDistance{100.0f};             // how far in front of the camera the shadows reach
        float shadowSoftness{1.0f};               // the size of the sun in degrees: how soft the edges of its shadows are
        ColorGrade grade;                         // contrast, saturation, warmth and vignette, after the curve
        bool ssgi{false};                         // light bounces off what is on the screen onto the rest
        float ssgiRadius{2.0f};                   // metres a ray looks
        float ssgiIntensity{1.0f};                // how much of the light found is added
        bool motionBlur{false};                   // the picture is smeared along the camera's movement
        float motionBlurStrength{0.5f};           // how much of the frame's movement
        bool taa{false};                          // the picture is the blend of frames drawn a fraction of a pixel apart
        float taaHistory{0.9f};                   // how much of the earlier frames stays
        bool dof{false};                          // what is not at the focus distance is blurred
        float dofFocusDistance{10.0f};            // metres
        float dofAperture{2.8f};                  // f-number
        float dofMaxBlur{12.0f};                  // pixels
        bool ssr{false};                          // surfaces that reflect show the picture itself
        float ssrDistance{20.0f};                 // metres
        float ssrIntensity{1.0f};
        bool ssao{false};                         // ambient light is dimmer in creases
        float ssaoRadius{0.5f};                   // metres
        float ssaoIntensity{1.0f};
        bool bloom{false};                        // light brighter than white glows
        float bloomIntensity{0.2f};               // how much of the glow is added
        bool environmentLighting{true};           // off: the scene's environment, if it has one, is ignored (the ambient light lights things)
        bool culling{true};                       // off: everything is drawn, in view or not
        bool instancing{true};                    // off: every object is a draw call of its own
        bool lightCulling{true};                  // off: every tile of the picture lists the nearest lights, whether they reach it or not
        float lodPixelError{1.0f};                // the pixels of difference a coarser level of detail of a mesh may cover (0: always the full mesh)
        friend bool operator==(const RenderSettings&, const RenderSettings&) = default;
    };

    // Whatever draws and can be told how: the one thing the settings controller needs of the renderer. (The Renderer is one; a test can use another.)
    class RenderSettingsSink {
    public:
        virtual ~RenderSettingsSink() = default;
        // Takes effect at the start of the next frame. Throws, and changes nothing, for a sample count the device does not support.
        virtual void setSettings(const RenderSettings& settings) = 0;
    };

    // The renderer's settings for the graphics settings of the engine.
    [[nodiscard]] inline RenderSettings renderSettingsFrom(const GraphicsSettings& graphics)
    {
        return {static_cast<uint32_t>(graphics.msaa), graphics.exposure, graphics.toneMapper, graphics.hdr, graphics.shadows, static_cast<uint32_t>(graphics.shadowCascades), graphics.shadowDistance, graphics.shadowSoftness, {graphics.contrast, graphics.saturation, graphics.warmth, graphics.vignette, graphics.vignetteRadius}, graphics.ssgi, graphics.ssgiRadius, graphics.ssgiIntensity, graphics.motionBlur, graphics.motionBlurStrength, graphics.taa, graphics.taaHistory, graphics.dof, graphics.dofFocusDistance, graphics.dofAperture, graphics.dofMaxBlur, graphics.ssr, graphics.ssrDistance, graphics.ssrIntensity, graphics.ssao, graphics.ssaoRadius, graphics.ssaoIntensity, graphics.bloom, graphics.bloomIntensity, graphics.environment, graphics.culling, graphics.instancing, graphics.lightCulling, graphics.lodPixelError};
    }

} // Lens::Internal
