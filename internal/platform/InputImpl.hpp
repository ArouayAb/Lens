#pragma once

#include <array>
#include "util/Log.hpp"
#include <lens/Input.hpp>

namespace Lens::Internal {

    // The keyboard and mouse state of one engine. Fed with events by the window (or by Engine::inputSink()), read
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

        // InputSink
        void keyEvent(Key key, bool down) override { update(keys_[index(key)], down); }
        void mouseButtonEvent(MouseButton button, bool down) override { update(buttons_[index(button)], down); }
        void cursorEvent(double x, double y) override;
        void scrollEvent(double amount) override { scroll_ += static_cast<float>(amount); }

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
        Vec2 position_{};
        Vec2 delta_{};
        float scroll_{0.0f};
        bool hasCursor_{false}; // the first cursor event must not look like a jump
    };

} // Lens::Internal
