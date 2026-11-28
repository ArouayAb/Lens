#pragma once

#include <lens/app/Window.hpp>

namespace Lens::Internal {

    // Where and how big a window is, in screen units.
    struct WindowGeometry {
        int x{100};
        int y{100};
        int width{1280};
        int height{720};
        friend bool operator==(const WindowGeometry&, const WindowGeometry&) = default;
    };

    // What the mode changes need of the window system. GlfwWindow is one; a test can be another, which records what it was told.
    class WindowSystem {
    public:
        virtual ~WindowSystem() = default;

        [[nodiscard]] virtual bool hasScreen() const = 0;      // false on a machine without a display: nothing to fill
        [[nodiscard]] virtual WindowGeometry geometry() const = 0;

        // A normal window with a title bar, at that place and size, off any monitor.
        virtual void makeWindowed(const WindowGeometry& where) = 0;
        // Undecorated and as big as the screen (leaving exclusive full screen first). Does nothing when there is no screen.
        virtual void makeBorderless() = 0;
        // Exclusive full screen: the window takes over the monitor and may change its resolution.
        virtual void makeExclusiveFullscreen() = 0;
        // A window with a title bar again, at that place and size (only such a window can go to the native full screen).
        virtual void restoreDecorated(const WindowGeometry& where) = 0;
        // The system's own animated full screen (macOS). Returns whether a change was started: false means the window was in that state already, and
        // no notification will follow.
        virtual bool requestNativeFullscreen(bool on) = 0;
    };

    // Which mode a window is in, and how it gets from one to another. It issues commands to a WindowSystem and knows nothing else, so every transition,
    // including the ones that need the system's animation to finish first, can be followed (and tested) without a screen.
    //
    // With `nativeFullscreen` (macOS) Fullscreen is the system's own, which is asynchronous: mode() is what is wanted, `transitioning` says a change that
    // we started is under way, and nativeFullscreenChanged() settles it, also when the player uses the green button. Without it, Fullscreen is exclusive
    // and every change is done at once.
    class WindowModes {
    public:
        WindowModes(WindowSystem& system, bool nativeFullscreen, WindowMode first = WindowMode::Windowed) :
            system_(system), native_(nativeFullscreen), mode_(first)
        {
        }

        [[nodiscard]] WindowMode mode() const noexcept { return mode_; }
        [[nodiscard]] bool transitioning() const noexcept { return transitioning_; }
        // Where the window goes back to when it is windowed again.
        [[nodiscard]] const WindowGeometry& windowed() const noexcept { return windowed_; }

        void setMode(WindowMode mode);

        // The size for the windowed mode, asked for while the window is in another mode: the window gets it when it goes back. False when the window is
        // windowed, and the caller has to resize it now.
        bool rememberSize(SizeI size) noexcept;

        // The system says the window entered (true) or left (false) the native full screen.
        void nativeFullscreenChanged(bool entered);

    private:
        void rememberWindow();
        void setModeNative(WindowMode mode);
        void setModeImmediate(WindowMode mode);

        WindowSystem& system_;
        bool native_;
        WindowMode mode_;
        bool transitioning_{false};
        WindowGeometry windowed_;
    };

} // Lens::Internal
