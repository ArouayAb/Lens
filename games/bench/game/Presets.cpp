#include "Presets.hpp"

#include <algorithm>

namespace Bench {

    void applyPreset(Lens::EngineSettings& settings, const Options& options)
    {
        Lens::GraphicsSettings& g = settings.graphics;
        g.vsync = Lens::VsyncMode::Off; // the time of a frame is the work, not the wait for the display
        g.windowSize = {options.resolution.width, options.resolution.height};
        switch (options.window) {
            case WindowChoice::Windowed: g.windowMode = Lens::WindowMode::Windowed; break;
            case WindowChoice::Borderless: g.windowMode = Lens::WindowMode::Borderless; break;
            case WindowChoice::Fullscreen: g.windowMode = Lens::WindowMode::Fullscreen; break;
        }
        g.hdr = true;
        g.toneMapper = Lens::ToneMapper::Aces;
        g.environment = true;
        g.culling = true;
        g.instancing = true;
        g.lightCulling = true;
        g.anisotropy = 16.0f;

        const int rank = static_cast<int>(options.preset); // 0 low .. 3 ultra
        g.msaa = rank == 3 ? 8 : rank == 2 ? 4 : rank == 1 ? 2 : 1; // limited to what the GPU does when the settings are applied
        g.textureMipSkip = rank >= 2 ? 0 : rank == 1 ? 1 : 2; // the lower presets load the textures smaller: they fit smaller machines
        g.shadows = rank == 3 ? Lens::ShadowQuality::High : rank == 2 ? Lens::ShadowQuality::Medium : rank == 1 ? Lens::ShadowQuality::Low : Lens::ShadowQuality::Off;
        g.shadowCascades = rank >= 2 ? Lens::maximumShadowCascades : 2;
        g.shadowSoftness = rank == 3 ? 2.0f : 1.0f;
        g.bloom = rank >= 1;
        g.bloomIntensity = 0.25f;
        g.ssao = rank >= 2;
        g.ssr = rank >= 3;
        g.ssgi = rank >= 3;
        g.taa = rank >= 2;
        g.motionBlur = rank >= 3;
        g.dof = false; // off: it blurred most of every picture (the focus is one distance; a street runs through many). Kept as a setting for a shot that wants it
        g.dofAperture = 3.0f; // a hint of it: the focus is where the camera looks, and things near it stay sharp
        g.dofMaxBlur = 4.0f;
        g.contrast = 1.08f;
        g.saturation = 1.1f;
        g.vignette = 0.25f;

        // The physics: 120 steps a second on high and ultra (240 with 40,000 bodies awake took 38 ms a step: the scene would not keep up with real time), and every thread the machine has.
        settings.physics.stepsPerSecond = rank >= 2 ? 120 : 60;
        settings.physics.maxBodies = Lens::maximumBodyLimit;
        settings.performance.threads = 0;

        // The profiler records every frame, and nothing else of the developer tools is on.
        settings.developer.enabled = true;
        settings.developer.overlay = false;
        settings.developer.profiler = true;
        settings.audio.master = options.quick ? 0.0f : 1.0f;
    }

} // Bench
