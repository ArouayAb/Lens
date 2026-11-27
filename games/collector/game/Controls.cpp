#include "Controls.hpp"

namespace Collector {

    Controls defineControls(Lens::Actions& actions)
    {
        using Lens::ActionKind;
        using Lens::GamepadAxis;
        using Lens::GamepadButton;
        using Lens::Key;

        Controls controls;
        controls.moveX = actions.define("move_x", ActionKind::Axis, "move left and right",
                                        {{Key::D, +1.0f}, {Key::Right, +1.0f}, {Key::A, -1.0f}, {Key::Left, -1.0f},
                                         {GamepadAxis::LeftX, +1.0f}, {GamepadButton::DpadRight, +1.0f}, {GamepadButton::DpadLeft, -1.0f}});
        controls.moveY = actions.define("move_y", ActionKind::Axis, "move forward and back",
                                        {{Key::S, +1.0f}, {Key::Down, +1.0f}, {Key::W, -1.0f}, {Key::Up, -1.0f},
                                         {GamepadAxis::LeftY, +1.0f}, {GamepadButton::DpadDown, +1.0f}, {GamepadButton::DpadUp, -1.0f}});
        controls.restart = actions.define("restart", ActionKind::Button, "new round", {Key::R, GamepadButton::Y});
        controls.quit = actions.define("quit", ActionKind::Button, "quit", {Key::Escape, GamepadButton::Back});
        return controls;
    }

} // Collector
