#pragma once

#include <array>
#include <cstddef>

namespace Lens::Platform {

    enum class Key { W, A, S, D, Q, E, Space, LeftShift, LeftControl, Escape, Left, Right, Up, Down, Count };
    enum class MouseButton { Left, Right, Middle, Count };

    // Keyboard and mouse state, updated by the window and read by the game each frame.
    // Typical use: input.newFrame(); window.pollEvents(); then ask isDown / wasPressed / mouseDelta.
    // The event functions are public so tests and other input sources can feed it too.
    class Input {
    public:
        // Forget what happened last frame (pressed/released flags, mouse movement). Held keys stay held.
        void newFrame();

        void keyEvent(Key key, bool down);
        void mouseButtonEvent(MouseButton button, bool down);
        void cursorEvent(double x, double y);
        void scrollEvent(double amount);

        [[nodiscard]] bool isDown(Key key) const { return keys_[index(key)].down; }
        [[nodiscard]] bool wasPressed(Key key) const { return keys_[index(key)].pressed; }   // went down this frame
        [[nodiscard]] bool wasReleased(Key key) const { return keys_[index(key)].released; } // went up this frame

        [[nodiscard]] bool isDown(MouseButton button) const { return buttons_[index(button)].down; }
        [[nodiscard]] bool wasPressed(MouseButton button) const { return buttons_[index(button)].pressed; }

        [[nodiscard]] double mouseX() const noexcept { return mouseX_; }
        [[nodiscard]] double mouseY() const noexcept { return mouseY_; }
        [[nodiscard]] double mouseDeltaX() const noexcept { return deltaX_; } // movement since newFrame()
        [[nodiscard]] double mouseDeltaY() const noexcept { return deltaY_; }
        [[nodiscard]] double scrollDelta() const noexcept { return scroll_; }

    private:
        struct ButtonState {
            bool down{false};
            bool pressed{false};
            bool released{false};
        };

        static constexpr size_t index(Key key) { return static_cast<size_t>(key); }
        static constexpr size_t index(MouseButton button) { return static_cast<size_t>(button); }
        static void update(ButtonState& state, bool down);

        std::array<ButtonState, static_cast<size_t>(Key::Count)> keys_{};
        std::array<ButtonState, static_cast<size_t>(MouseButton::Count)> buttons_{};
        double mouseX_{0.0};
        double mouseY_{0.0};
        double deltaX_{0.0};
        double deltaY_{0.0};
        double scroll_{0.0};
        bool hasCursor_{false}; // the first cursor event must not look like a jump
    };

} // Lens::Platform
