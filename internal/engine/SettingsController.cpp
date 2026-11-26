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
        bool adjusted = false;
        settings_ = clampSettings(wanted, capabilities_, &adjusted);
        device_.setAnisotropyCeiling(settings_.graphics.anisotropy);
    }

    void SettingsController::putIntoEffect()
    {
        if (target_) {
            target_->setVsync(toRhi(settings_.graphics.vsync));
        }
        if (renderer_) {
            renderer_->setSamples(static_cast<uint32_t>(settings_.graphics.msaa));
            renderer_->setExposure(settings_.graphics.exposure);
            renderer_->setToneMapper(settings_.graphics.toneMapper);
            renderer_->setHdr(settings_.graphics.hdr);
            renderer_->setShadowQuality(settings_.graphics.shadows);
            renderer_->setEnvironmentLighting(settings_.graphics.environment);
        }
        if (window_) {
            window_->setMode(settings_.graphics.windowMode);
            if (settings_.graphics.windowMode == WindowMode::Windowed) {
                window_->resize(settings_.graphics.windowSize);
            }
        }
    }

    ApplyResult SettingsController::apply(const EngineSettings& wanted)
    {
        ApplyResult result;
        const EngineSettings limited = clampSettings(wanted, capabilities_, &result.adjusted);
        const GraphicsSettings& before = settings_.graphics;
        const GraphicsSettings& after = limited.graphics;

        if (after.vsync != before.vsync && target_) {
            target_->setVsync(toRhi(after.vsync));
        }
        if (after.msaa != before.msaa && renderer_) {
            renderer_->setSamples(static_cast<uint32_t>(after.msaa)); // the scene image is made again at the start of the next frame
        }
        if (window_) {
            if (after.windowMode != before.windowMode) window_->setMode(after.windowMode);
            if (after.windowMode == WindowMode::Windowed && after.windowSize != before.windowSize) window_->resize(after.windowSize);
        }
        if (renderer_) {
            renderer_->setExposure(after.exposure);
            renderer_->setToneMapper(after.toneMapper);
            renderer_->setHdr(after.hdr);
            renderer_->setShadowQuality(after.shadows);
            renderer_->setEnvironmentLighting(after.environment);
        }
        if (after.anisotropy != before.anisotropy) {
            device_.setAnisotropyCeiling(after.anisotropy); // waits for the GPU and rebuilds the samplers
        }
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
