#include "engine/SettingsController.hpp"
#include "util/Log.hpp"

#include "engine/SettingsImpl.hpp"

namespace Lens::Internal {

    namespace {

        // The public and the rendering-interface enums have the same order; the mapping is written out anyway, so a change in
        // one of them cannot silently change the meaning.
        Rhi::VsyncMode toRhi(VsyncMode mode)
        {
            switch (mode) {
                case VsyncMode::Off: return Rhi::VsyncMode::Off;
                case VsyncMode::On: return Rhi::VsyncMode::On;
                case VsyncMode::LowLatency: return Rhi::VsyncMode::LowLatency;
            }
            return Rhi::VsyncMode::On;
        }

    } // namespace

    SettingsController::SettingsController(const EngineSettings& wanted, const Capabilities& capabilities, Rhi::Device& device,
                                           Rhi::RenderTarget* target, GlfwWindow* window) :
        capabilities_(capabilities), device_(device), target_(target), window_(window)
    {
        settings_ = clampSettings(wanted, capabilities_, nullptr);
        device_.setAnisotropyCeiling(settings_.graphics.anisotropy);
    }

    void SettingsController::putIntoEffect()
    {
        pushGraphics(nullptr, settings_.graphics);
    }

    // One path for the first time and for every change: `before` is what is in effect now, or null the first time, when everything is "changed". The
    // things that cost something (a swapchain, a window, the samplers of every texture) are only pushed when they changed; the renderer's flags are
    // plain numbers and are always set.
    void SettingsController::pushGraphics(const GraphicsSettings* before, const GraphicsSettings& after)
    {
        const auto changed = [&](auto GraphicsSettings::*member) { return before == nullptr || before->*member != after.*member; };

        if (target_ && changed(&GraphicsSettings::vsync)) {
            target_->setVsync(toRhi(after.vsync));
        }
        if (renderer_) {
            if (changed(&GraphicsSettings::msaa)) renderer_->setSamples(static_cast<uint32_t>(after.msaa)); // the scene image is made again at the start of the next frame
            renderer_->setExposure(after.exposure);
            renderer_->setToneMapper(after.toneMapper);
            renderer_->setHdr(after.hdr);
            renderer_->setShadowQuality(after.shadows);
            renderer_->setEnvironmentLighting(after.environment);
        }
        if (window_) {
            if (changed(&GraphicsSettings::windowMode)) window_->setMode(after.windowMode);
            if (after.windowMode == WindowMode::Windowed && changed(&GraphicsSettings::windowSize)) window_->resize(after.windowSize);
        }
        // Not the first time: the constructor already set the ceiling, before any texture existed, and setting it again waits for the GPU.
        if (before != nullptr && changed(&GraphicsSettings::anisotropy)) {
            device_.setAnisotropyCeiling(after.anisotropy); // waits for the GPU and rebuilds the samplers
        }
    }

    ApplyResult SettingsController::apply(const EngineSettings& wanted)
    {
        ApplyResult result;
        const EngineSettings limited = clampSettings(wanted, capabilities_, &result.adjusted);
        pushGraphics(&settings_.graphics, limited.graphics); // if this throws, the settings in force are left as they were
        settings_ = limited;
        result.applied = true;
        LENS_LOG(info, "Settings applied{}", result.adjusted ? " (some values were limited to what this machine supports)" : "");
        return result;
    }

    void SettingsController::adoptWindowMode(WindowMode mode)
    {
        settings_.graphics.windowMode = mode;
    }

    void SettingsController::toggleOverlay()
    {
        settings_.developer.overlay = !settings_.developer.overlay;
    }

} // Lens::Internal
