#include <lens/platform/Input.hpp>

namespace Lens::Platform {

    void Input::newFrame()
    {
        for (ButtonState& state : keys_) {
            state.pressed = false;
            state.released = false;
        }
        for (ButtonState& state : buttons_) {
            state.pressed = false;
            state.released = false;
        }
        deltaX_ = 0.0;
        deltaY_ = 0.0;
        scroll_ = 0.0;
    }

    void Input::update(ButtonState& state, bool down)
    {
        if (down && !state.down) state.pressed = true;     // key repeat events do not count as new presses
        if (!down && state.down) state.released = true;
        state.down = down;
    }

    void Input::keyEvent(Key key, bool down)
    {
        update(keys_[index(key)], down);
    }

    void Input::mouseButtonEvent(MouseButton button, bool down)
    {
        update(buttons_[index(button)], down);
    }

    void Input::cursorEvent(double x, double y)
    {
        if (hasCursor_) {
            deltaX_ += x - mouseX_;
            deltaY_ += y - mouseY_;
        }
        mouseX_ = x;
        mouseY_ = y;
        hasCursor_ = true;
    }

    void Input::scrollEvent(double amount)
    {
        scroll_ += amount;
    }

} // Lens::Platform
