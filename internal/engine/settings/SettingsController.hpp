#pragma once

#include <lens/app/Settings.hpp>
#include <lens/app/Window.hpp>
#include "engine/input/ActionsImpl.hpp"
#include "engine/frame/RenderSettings.hpp"
#include "platform/input/InputImpl.hpp"
#include "rhi/Device.hpp"
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    class AssetsImpl;

    // Keeps the engine's current settings and what the machine supports, and is the only thing that puts settings into effect: it limits
    // what is asked for to the capabilities, and passes the result on to the window, the render target and the device. It does not decide
    // when settings change (the game, or the player's keys, do) and does not show anything.
    //
    // The device, the target and the window must outlive it. The target and the window are null in a headless engine.
    class SettingsController {
    public:
        // Limits `wanted` to `capabilities`, and sets the device's anisotropy ceiling at once, so the first textures are made with it.
        // Nothing else is put into effect until putIntoEffect(): the renderer is made in between.
        SettingsController(const EngineSettings& wanted, const Capabilities& capabilities, Rhi::Device& device, Rhi::RenderTarget* target,
                           Window* window);

        [[nodiscard]] const EngineSettings& current() const { return settings_; }
        [[nodiscard]] const Capabilities& capabilities() const { return capabilities_; }

        // The renderer, once it exists (it is made after the assets, which are made after this controller). Anti-aliasing and the look of the picture
        // belong to it. Null in a headless engine. It must outlive this controller or be set to null first.
        void setRenderer(RenderSettingsSink* renderer) { renderer_ = renderer; }

        // The assets, once they exist (before putIntoEffect): the settings that decide how textures are loaded belong to them. They must outlive this controller or be set to null first.
        void setAssets(AssetsImpl* assets) { assets_ = assets; }

        // The input and the actions, which the mouse and gamepad settings are for. They must outlive this controller or be set to null first.
        void setInput(InputImpl* input, ActionsImpl* actions) { input_ = input; actions_ = actions; }

        // Puts every setting into effect: vsync, anti-aliasing, window mode and size, the mouse and the gamepad.
        void putIntoEffect();

        // Limits `wanted` to the capabilities and puts into effect what differs from the current settings. `adjusted` tells whether anything
        // had to be limited. Throws if the window, target or device refuse; the current settings are then left as they were.
        ApplyResult apply(const EngineSettings& wanted);

        // The player changed the window mode without us (the green button on macOS, the system's own shortcuts): the setting follows the window.
        void adoptWindowMode(WindowMode mode);

        // The overlay key was pressed.
        void toggleOverlay();

    private:
        void pushGraphics(const GraphicsSettings* before, const GraphicsSettings& after);
        void pushInput(const InputSettings& input);

        EngineSettings settings_;
        Capabilities capabilities_;
        Rhi::Device& device_;
        Rhi::RenderTarget* target_;
        Window* window_;
        RenderSettingsSink* renderer_{nullptr};
        AssetsImpl* assets_{nullptr};
        InputImpl* input_{nullptr};
        ActionsImpl* actions_{nullptr};
    };

} // Lens::Internal
