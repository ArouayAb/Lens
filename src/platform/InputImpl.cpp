#include "platform/InputImpl.hpp"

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

} // Lens::Internal
