#include "platform/input/InputImpl.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    void InputImpl::newFrame()
    {
        for (ButtonState& state : keys_) {
            state.pressed = false;
            state.released = false;
        }
        for (ButtonState& state : buttons_) {
            state.pressed = false;
            state.released = false;
        }
        for (Pad& pad : pads_) {
            for (ButtonState& state : pad.buttons) {
                state.pressed = false;
                state.released = false;
            }
        }
        delta_ = {};
        scroll_ = 0.0f;
    }

    void InputImpl::update(ButtonState& state, bool down)
    {
        if (down && !state.down) state.pressed = true;     // key repeat events do not count as new presses
        if (!down && state.down) state.released = true;
        state.down = down;
    }

    void InputImpl::cursorEvent(double x, double y)
    {
        const Vec2 now{static_cast<float>(x), static_cast<float>(y)};
        if (hasCursor_) {
            delta_ += now - position_;
        }
        position_ = now;
        hasCursor_ = true;
    }

    int InputImpl::gamepadCount() const
    {
        int count = 0;
        for (const Pad& pad : pads_) count += pad.connected ? 1 : 0;
        return count;
    }

    void InputImpl::setGamepadDeadZone(float deadZone)
    {
        deadZone_ = std::isnan(deadZone) ? 0.0f : std::clamp(deadZone, 0.0f, 0.95f);
    }

    float InputImpl::axis(GamepadAxis axis, int pad) const
    {
        if (!gamepadConnected(pad)) return 0.0f;
        const float raw = pads_[static_cast<size_t>(pad)].axes[index(axis)];
        const float size = std::fabs(raw);
        if (size <= deadZone_) return 0.0f;
        return std::copysign((size - deadZone_) / (1.0f - deadZone_), raw); // from the edge of the dead zone to 1, so the whole range is still used
    }

    void InputImpl::gamepadEvent(int pad, bool connected)
    {
        if (!validPad(pad)) return;
        Pad& state = pads_[static_cast<size_t>(pad)];
        if (!connected) {
            for (ButtonState& button : state.buttons) update(button, false); // pulling it out lets go of everything it held
            state.axes.fill(0.0f);
        }
        state.connected = connected;
    }

    void InputImpl::gamepadButtonEvent(int pad, GamepadButton button, bool down)
    {
        if (!validPad(pad) || button == GamepadButton::Count) return;
        Pad& state = pads_[static_cast<size_t>(pad)];
        state.connected = true; // a pad that sends events is there
        update(state.buttons[index(button)], down);
    }

    void InputImpl::gamepadAxisEvent(int pad, GamepadAxis axis, float value)
    {
        if (!validPad(pad) || axis == GamepadAxis::Count) return;
        Pad& state = pads_[static_cast<size_t>(pad)];
        state.connected = true;
        state.axes[index(axis)] = std::isnan(value) ? 0.0f : std::clamp(value, -1.0f, 1.0f);
    }

} // Lens::Internal
