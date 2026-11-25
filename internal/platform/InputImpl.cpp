#include "platform/InputImpl.hpp"
#include "util/Log.hpp"

namespace Lens::Internal {

    void InputImpl::newFrame()
    {
        LENS_LOG_BEGIN(trace, "InputImpl::newFrame");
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
        LENS_LOG_END(trace, "InputImpl::newFrame");
    }

    void InputImpl::update(ButtonState& state, bool down)
    {
        LENS_LOG_BEGIN(trace, "InputImpl::update", state, down);
        if (down && !state.down) state.pressed = true;     // key repeat events do not count as new presses
        if (!down && state.down) state.released = true;
        state.down = down;
        LENS_LOG_END(trace, "InputImpl::update");
    }

    void InputImpl::cursorEvent(double x, double y)
    {
        LENS_LOG_BEGIN(trace, "InputImpl::cursorEvent", x, y);
        const Vec2 now{static_cast<float>(x), static_cast<float>(y)};
        if (hasCursor_) {
            delta_ += now - position_;
        }
        position_ = now;
        hasCursor_ = true;
        LENS_LOG_END(trace, "InputImpl::cursorEvent");
    }

} // Lens::Internal
