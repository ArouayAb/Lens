#include "engine/SettingsController.hpp"
#include "util/Log.hpp"

#include "engine/SettingsImpl.hpp"

namespace Lens::Internal {

    namespace {

        // The public and the rendering-interface enums have the same order; the mapping is written out anyway, so a change in
        // one of them cannot silently change the meaning.
        Rhi::VsyncMode toRhi(VsyncMode mode)
        {
            LENS_LOG_BEGIN(debug, "toRhi", mode);
            switch (mode) {
                case VsyncMode::Off: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::Off); return Rhi::VsyncMode::Off; }
                case VsyncMode::On: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::On); return Rhi::VsyncMode::On; }
                case VsyncMode::LowLatency: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::LowLatency); return Rhi::VsyncMode::LowLatency; }
            }
            { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::On); return Rhi::VsyncMode::On; }
        }

    } // namespace

    SettingsController::SettingsController(const EngineSettings& wanted, const Capabilities& capabilities, Rhi::Device& device,
                                           Rhi::RenderTarget* target, GlfwWindow* window) :
        capabilities_(capabilities), device_(device), target_(target), window_(window)
    {
        LENS_LOG_BEGIN(info, "SettingsController::SettingsController", wanted, capabilities, target, window);
        bool adjusted = false;
        settings_ = clampSettings(wanted, capabilities_, &adjusted);
        device_.setAnisotropyCeiling(settings_.graphics.anisotropy);
        LENS_LOG_END(info, "SettingsController::SettingsController");
    }

    void SettingsController::putIntoEffect()
    {
        LENS_LOG_BEGIN(info, "SettingsController::putIntoEffect");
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
        LENS_LOG_END(info, "SettingsController::putIntoEffect");
    }

    ApplyResult SettingsController::apply(const EngineSettings& wanted)
    {
        LENS_LOG_BEGIN(info, "SettingsController::apply", wanted);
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
        LENS_RETURN(info, "SettingsController::apply", result);
    }

    void SettingsController::adoptWindowMode(WindowMode mode)
    {
        LENS_LOG_BEGIN(debug, "SettingsController::adoptWindowMode", mode);
        settings_.graphics.windowMode = mode;
        LENS_LOG_END(debug, "SettingsController::adoptWindowMode");
    }

    void SettingsController::toggleOverlay()
    {
        LENS_LOG_BEGIN(debug, "SettingsController::toggleOverlay");
        settings_.developer.overlay = !settings_.developer.overlay;
        LENS_LOG_END(debug, "SettingsController::toggleOverlay");
    }

} // Lens::Internal
