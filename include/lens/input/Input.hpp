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
        // Punctuation, as the key is called on a US keyboard (it is the place of the key that counts, not what a layout prints on it).
        Minus, Equal, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe, Comma, Period, Slash, GraveAccent,
        CapsLock, ScrollLock, NumLock, PrintScreen, Pause, Menu, LeftSuper, RightSuper, // Super is the Windows key, or Command on a Mac
        Kp0, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9, KpDecimal, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter, KpEqual, // the number pad
        F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,
        Count
    };

    enum class MouseButton : uint8_t { Left, Right, Middle, Extra1, Extra2, Count }; // Extra1 and Extra2 are the buttons at the side

    // The buttons and sticks of a gamepad, named as on an Xbox controller (other controllers are mapped to the same layout: A is the bottom button of the
    // four on the right, whatever it says on it).
    enum class GamepadButton : uint8_t {
        A, B, X, Y,
        LeftBumper, RightBumper, Back, Start, Guide, LeftThumb, RightThumb, // the thumbs are the buttons under the sticks (pressing a stick in)
        DpadUp, DpadDown, DpadLeft, DpadRight,
        Count
    };
    enum class GamepadAxis : uint8_t {
        LeftX,        // -1 is left, +1 is right
        LeftY,        // -1 is up (away from you), +1 is down: the same way as a position on the screen
        RightX,
        RightY,
        LeftTrigger,  // 0 is let go, 1 is pressed all the way
        RightTrigger,
        Count
    };

    // How many gamepads are looked at. A gamepad has a slot from 0 to maxGamepads - 1 and keeps it while it is plugged in.
    inline constexpr int maxGamepads = 4;

    // Keyboard, mouse and gamepad state, as seen by the current frame. Read it from an Entity (Entity::input) or from your own loop (Engine::input()).
    // For "what the player wants to do" rather than "which key is down", see Actions: it also lets the player change the keys.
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

        // Gamepads. `pad` is the slot, from 0 to maxGamepads - 1; a slot with nothing plugged in is not connected and has nothing pressed.
        [[nodiscard]] virtual bool gamepadConnected(int pad) const = 0;
        [[nodiscard]] virtual int gamepadCount() const = 0; // how many are connected
        [[nodiscard]] virtual bool isDown(GamepadButton button, int pad) const = 0;
        [[nodiscard]] virtual bool wasPressed(GamepadButton button, int pad) const = 0;
        [[nodiscard]] virtual bool wasReleased(GamepadButton button, int pad) const = 0;
        // How far a stick or a trigger is moved, from -1 to 1 (0 to 1 for triggers). A little movement near the middle is ignored, so a stick that does not
        // quite rest at the middle does not drift: how much is settings().input.gamepadDeadZone.
        [[nodiscard]] virtual float axis(GamepadAxis axis, int pad) const = 0;

    protected:
        ~Input() = default; // owned by the Engine, never deleted by users
    };

    // Feeds input into the engine without a real keyboard, mouse or gamepad: automated tests, replays, remote control.
    // A window feeds the same events itself. Obtain it from Engine::inputSink().
    class InputSink {
    public:
        virtual void keyEvent(Key key, bool down) = 0;
        virtual void mouseButtonEvent(MouseButton button, bool down) = 0;
        virtual void cursorEvent(double x, double y) = 0;
        virtual void scrollEvent(double amount) = 0;
        // A gamepad was plugged in or pulled out (pulling it out lets go of everything it held).
        virtual void gamepadEvent(int pad, bool connected) = 0;
        virtual void gamepadButtonEvent(int pad, GamepadButton button, bool down) = 0;
        // The raw position of a stick or trigger, before the dead zone.
        virtual void gamepadAxisEvent(int pad, GamepadAxis axis, float value) = 0;

    protected:
        ~InputSink() = default;
    };

} // Lens
