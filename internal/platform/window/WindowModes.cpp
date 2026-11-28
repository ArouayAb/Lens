#include "platform/window/WindowModes.hpp"

namespace Lens::Internal {

    void WindowModes::rememberWindow()
    {
        windowed_ = system_.geometry();
    }

    bool WindowModes::rememberSize(SizeI size) noexcept
    {
        if (mode_ == WindowMode::Windowed) return false;
        windowed_.width = size.width;
        windowed_.height = size.height;
        return true;
    }

    void WindowModes::setMode(WindowMode mode)
    {
        if (mode == mode_) return;
        if (native_) {
            setModeNative(mode);
        } else {
            setModeImmediate(mode);
        }
    }

    void WindowModes::setModeNative(WindowMode mode)
    {
        if (transitioning_) {
            mode_ = mode; // the system is still animating: this is settled when it is done
            return;
        }
        if (mode_ == WindowMode::Fullscreen) {
            // Out of native full screen first; the window is only back (and can be made borderless) when the system says so.
            mode_ = mode;
            transitioning_ = system_.requestNativeFullscreen(false);
            if (!transitioning_ && mode == WindowMode::Borderless) system_.makeBorderless();
            return;
        }
        if (mode == WindowMode::Fullscreen) {
            if (mode_ == WindowMode::Windowed) {
                rememberWindow(); // remember the window before it leaves
            } else {
                system_.restoreDecorated(windowed_); // borderless: only a window with a title bar can go full screen, so make it one again, where it was
            }
            mode_ = WindowMode::Fullscreen;
            transitioning_ = system_.requestNativeFullscreen(true);
            return;
        }
        setModeImmediate(mode); // between windowed and borderless nothing is animated
    }

    void WindowModes::setModeImmediate(WindowMode mode)
    {
        if (mode != WindowMode::Windowed && !system_.hasScreen()) return; // no screen to fill (a headless machine)
        if (mode_ == WindowMode::Windowed) rememberWindow();

        switch (mode) {
            case WindowMode::Windowed: system_.makeWindowed(windowed_); break;
            case WindowMode::Borderless: system_.makeBorderless(); break;
            case WindowMode::Fullscreen: system_.makeExclusiveFullscreen(); break;
        }
        mode_ = mode;
    }

    void WindowModes::nativeFullscreenChanged(bool entered)
    {
        const bool ours = transitioning_;
        transitioning_ = false;
        if (!ours) { // the player did it: the green button, or the system's keys
            mode_ = entered ? WindowMode::Fullscreen : WindowMode::Windowed;
            return;
        }
        // A change we started has finished. A different mode may have been asked for meanwhile (a key pressed during the animation): go on.
        if (entered) {
            if (mode_ != WindowMode::Fullscreen) transitioning_ = system_.requestNativeFullscreen(false);
            return;
        }
        if (mode_ == WindowMode::Fullscreen) {
            transitioning_ = system_.requestNativeFullscreen(true);
        } else if (mode_ == WindowMode::Borderless) {
            system_.makeBorderless();
        }
    }

} // Lens::Internal
