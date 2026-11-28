#pragma once

#include <array>
#include <lens/input/Input.hpp>

namespace Lens::Internal {

    // The keyboard, mouse and gamepad state of one engine. Fed with events by the window (or by Engine::inputSink()), read
    // through the Input interface. endFrame clears what only lasts for one frame.
    class InputImpl final : public Input, public InputSink {
    public:
        // Forget what happened this frame (pressed/released flags, mouse movement). Held keys stay held.
        void newFrame();

        // Input
        bool isDown(Key key) const override { return keys_[index(key)].down; }
        bool wasPressed(Key key) const override { return keys_[index(key)].pressed; }
        bool wasReleased(Key key) const override { return keys_[index(key)].released; }
        bool isDown(MouseButton button) const override { return buttons_[index(button)].down; }
        bool wasPressed(MouseButton button) const override { return buttons_[index(button)].pressed; }
        bool wasReleased(MouseButton button) const override { return buttons_[index(button)].released; }
        Vec2 mousePosition() const override { return position_; }
        Vec2 mouseDelta() const override { return delta_; }
        float scrollDelta() const override { return scroll_; }
        bool gamepadConnected(int pad) const override { return validPad(pad) && pads_[static_cast<size_t>(pad)].connected; }
        int gamepadCount() const override;
        bool isDown(GamepadButton button, int pad) const override { return validPad(pad) && pads_[static_cast<size_t>(pad)].buttons[index(button)].down; }
        bool wasPressed(GamepadButton button, int pad) const override { return validPad(pad) && pads_[static_cast<size_t>(pad)].buttons[index(button)].pressed; }
        bool wasReleased(GamepadButton button, int pad) const override { return validPad(pad) && pads_[static_cast<size_t>(pad)].buttons[index(button)].released; }
        float axis(GamepadAxis axis, int pad) const override;

        // How far the middle of a stick is ignored, from 0 (nothing) to below 1. A stick moved more than that is scaled so that it still reaches 1.
        void setGamepadDeadZone(float deadZone);
        [[nodiscard]] float gamepadDeadZone() const noexcept { return deadZone_; }

        // InputSink
        void keyEvent(Key key, bool down) override { update(keys_[index(key)], down); }
        void mouseButtonEvent(MouseButton button, bool down) override { update(buttons_[index(button)], down); }
        void cursorEvent(double x, double y) override;
        void scrollEvent(double amount) override { scroll_ += static_cast<float>(amount); }
        void gamepadEvent(int pad, bool connected) override;
        void gamepadButtonEvent(int pad, GamepadButton button, bool down) override;
        void gamepadAxisEvent(int pad, GamepadAxis axis, float value) override;

    private:
        struct ButtonState {
            bool down{false};
            bool pressed{false};
            bool released{false};
        };

        struct Pad {
            bool connected{false};
            std::array<ButtonState, static_cast<size_t>(GamepadButton::Count)> buttons{};
            std::array<float, static_cast<size_t>(GamepadAxis::Count)> axes{};
        };

        static constexpr bool validPad(int pad) { return pad >= 0 && pad < maxGamepads; }
        static constexpr size_t index(GamepadButton button) { return static_cast<size_t>(button); }
        static constexpr size_t index(GamepadAxis axis) { return static_cast<size_t>(axis); }
        static constexpr size_t index(Key key) { return static_cast<size_t>(key); }
        static constexpr size_t index(MouseButton button) { return static_cast<size_t>(button); }
        static void update(ButtonState& state, bool down);

        std::array<ButtonState, static_cast<size_t>(Key::Count)> keys_{};
        std::array<ButtonState, static_cast<size_t>(MouseButton::Count)> buttons_{};
        std::array<Pad, maxGamepads> pads_{};
        float deadZone_{0.15f};
        Vec2 position_{};
        Vec2 delta_{};
        float scroll_{0.0f};
        bool hasCursor_{false}; // the first cursor event must not look like a jump
    };

} // Lens::Internal
