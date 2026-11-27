#pragma once

#include <lens/core/Rect.hpp>

namespace Lens {

    // Windowed: a normal window. Borderless: a window without decorations that covers the whole screen at the screen's native
    // resolution (switching away is instant). Fullscreen: the window takes over the screen and may change its resolution.
    // macOS does not offer Fullscreen (see Capabilities): its full-screen mode drops to a lower resolution that the system
    // then stretches, which blurs everything. Use Borderless there.
    enum class WindowMode { Windowed, Borderless, Fullscreen };

    // The window of an Engine that was not created headless. Owned by the engine.
    class Window {
    public:
        // Size in screen units, and size of the drawable area in pixels (twice as large on Retina displays).
        [[nodiscard]] virtual SizeI size() const = 0;
        [[nodiscard]] virtual SizeI framebufferSize() const = 0;
        // Pixels of the drawable area per screen unit: 1 on an ordinary screen, 2 on a Retina screen. Things drawn at a fixed
        // size (text, interface) multiply their size by this to look the same size on every screen.
        [[nodiscard]] virtual float contentScale() const = 0;

        virtual void setTitle(const char* title) = 0;
        // The title as it is shown: what setTitle was given, plus what the engine adds to it (the list of controls while the
        // developer tools are enabled). The pointer stays valid until the title next changes.
        [[nodiscard]] virtual const char* title() const = 0;
        // Sets the size of the window when it is windowed. In another mode the size is kept, and the window gets it when it goes back to Windowed.
        virtual void resize(SizeI size) = 0;

        // Switches between windowed, borderless and fullscreen. Going back to Windowed restores the size and place the
        // window had before.
        virtual void setMode(WindowMode mode) = 0;
        [[nodiscard]] virtual WindowMode mode() const = 0;

        // Ask the window to close. Engine::beginFrame() then returns false.
        virtual void requestClose() = 0;
        [[nodiscard]] virtual bool closeRequested() const = 0;

        // Hides the cursor and reports unlimited relative movement, as used by mouse-look cameras.
        virtual void setCursorCaptured(bool captured) = 0;

    protected:
        ~Window() = default; // owned by the Engine
    };

} // Lens
