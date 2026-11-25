#pragma once

#include <cstdint>
#include <lens/core/Vec2.hpp>

namespace Lens {

    enum class Key : uint16_t {
        A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
        F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
        Space, Enter, Escape, Tab, Backspace, Delete, Insert, Home, End, PageUp, PageDown,
        Left, Right, Up, Down,
        LeftShift, RightShift, LeftControl, RightControl, LeftAlt, RightAlt,
        Count
    };

    enum class MouseButton : uint8_t { Left, Right, Middle, Count };

    // Keyboard and mouse state, as seen by the current frame. Read it from scripts (ScriptContext::input) or from
    // your own loop (Engine::input()). Gamepads will come later.
    class Input {
    public:
        // Is the key held down right now?
        [[nodiscard]] virtual bool isDown(Key key) const = 0;
        // Did it go down / come up since the last frame? (Key repeat from the operating system does not count.)
        [[nodiscard]] virtual bool wasPressed(Key key) const = 0;
        [[nodiscard]] virtual bool wasReleased(Key key) const = 0;

        [[nodiscard]] virtual bool isDown(MouseButton button) const = 0;
        [[nodiscard]] virtual bool wasPressed(MouseButton button) const = 0;
        [[nodiscard]] virtual bool wasReleased(MouseButton button) const = 0;

        // Cursor position in window pixels, how far it moved since the last frame, and how much the wheel turned.
        [[nodiscard]] virtual Vec2 mousePosition() const = 0;
        [[nodiscard]] virtual Vec2 mouseDelta() const = 0;
        [[nodiscard]] virtual float scrollDelta() const = 0;

    protected:
        ~Input() = default; // owned by the Engine, never deleted by users
    };

    // Feeds input into the engine without a real keyboard or mouse: automated tests, replays, remote control.
    // A window feeds the same events itself. Obtain it from Engine::inputSink().
    class InputSink {
    public:
        virtual void keyEvent(Key key, bool down) = 0;
        virtual void mouseButtonEvent(MouseButton button, bool down) = 0;
        virtual void cursorEvent(double x, double y) = 0;
        virtual void scrollEvent(double amount) = 0;

    protected:
        ~InputSink() = default;
    };

} // Lens
