#pragma once

#include <lens/core/Rect.hpp>

namespace Lens {

    // The window of an Engine that was not created headless. Owned by the engine.
    class Window {
    public:
        // Size in screen units, and size of the drawable area in pixels (twice as large on Retina displays).
        [[nodiscard]] virtual SizeI size() const = 0;
        [[nodiscard]] virtual SizeI framebufferSize() const = 0;

        virtual void setTitle(const char* title) = 0;
        virtual void resize(SizeI size) = 0;

        // Ask the window to close. Engine::beginFrame() then returns false.
        virtual void requestClose() = 0;
        [[nodiscard]] virtual bool closeRequested() const = 0;

        // Hides the cursor and reports unlimited relative movement, as used by mouse-look cameras.
        virtual void setCursorCaptured(bool captured) = 0;

    protected:
        ~Window() = default; // owned by the Engine
    };

} // Lens
