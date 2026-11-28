#include "engine/settings/SettingsController.hpp"
#include "util/diagnostics/Log.hpp"

#include "engine/assets/AssetsImpl.hpp"
#include "engine/settings/SettingsImpl.hpp"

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
                                           Rhi::RenderTarget* target, Window* window) :
        capabilities_(capabilities), device_(device), target_(target), window_(window)
    {
        settings_ = clampSettings(wanted, capabilities_, nullptr);
        device_.setAnisotropyCeiling(settings_.graphics.anisotropy);
    }

    void SettingsController::putIntoEffect()
    {
        pushGraphics(nullptr, settings_.graphics);
        pushInput(settings_.input);
    }

    void SettingsController::pushInput(const InputSettings& input)
    {
        if (input_) input_->setGamepadDeadZone(input.gamepadDeadZone);
        if (actions_) actions_->setMouse(input.mouseSensitivity, input.invertY);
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
            renderer_->setSettings(renderSettingsFrom(after)); // the scene image is made again at the start of the next frame, if the new settings need it
        }
        if (assets_ && changed(&GraphicsSettings::textureMipSkip)) assets_->setTextureMipSkip(after.textureMipSkip);
        if (window_) {
            if (changed(&GraphicsSettings::windowMode)) window_->setMode(after.windowMode);
            // Also while the window is not windowed: it keeps the size for when it is again (see Window::resize).
            if (changed(&GraphicsSettings::windowSize)) window_->resize(after.windowSize);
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
        pushInput(limited.input);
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
