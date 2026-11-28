#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <lens/Handles.hpp>
#include <lens/input/Input.hpp>
#include <lens/core/Math.hpp>

namespace Lens {

    // How far the mouse moved since the last frame (in pixels, times the mouse sensitivity of the settings, and up is up when the settings say so), or
    // how far the wheel turned.
    enum class MouseAxis : uint8_t { MoveX, MoveY, Scroll };

    // Something the player can press or move that an action can be bound to: a key, a mouse button, the mouse itself, a gamepad button, a stick or a
    // trigger. It converts from each of them, so a list of bindings reads `{Key::Space, GamepadButton::A}`. For an action that is an axis, `scale` is
    // what the source adds when it is pressed all the way (or moved all the way): +1 for the positive side, -1 for the negative one.
    struct InputSource {
        enum class Type : uint8_t { None, Key, MouseButton, MouseAxis, GamepadButton, GamepadAxis };

        Type type{Type::None};
        uint16_t code{0}; // the Key, MouseButton, MouseAxis, GamepadButton or GamepadAxis, as a number
        float scale{1.0f};

        constexpr InputSource() = default;
        constexpr InputSource(Lens::Key key, float scale_ = 1.0f) : type(Type::Key), code(static_cast<uint16_t>(key)), scale(scale_) {}
        constexpr InputSource(Lens::MouseButton button, float scale_ = 1.0f) : type(Type::MouseButton), code(static_cast<uint16_t>(button)), scale(scale_) {}
        constexpr InputSource(Lens::MouseAxis axis, float scale_ = 1.0f) : type(Type::MouseAxis), code(static_cast<uint16_t>(axis)), scale(scale_) {}
        constexpr InputSource(Lens::GamepadButton button, float scale_ = 1.0f) : type(Type::GamepadButton), code(static_cast<uint16_t>(button)), scale(scale_) {}
        constexpr InputSource(Lens::GamepadAxis axis, float scale_ = 1.0f) : type(Type::GamepadAxis), code(static_cast<uint16_t>(axis)), scale(scale_) {}

        friend constexpr bool operator==(const InputSource&, const InputSource&) = default;
    };

    // A button is down or not. An axis has a value from -1 to 1 (it adds up what its bindings give).
    enum class ActionKind { Button, Axis };

    // What the player can do in your game, by name, and which inputs do it. Your code asks "was jump pressed", "how far is move_x"; the player decides which
    // keys, buttons and sticks those are, and the choice is saved in the settings file. The game gives the first answer (the default bindings).
    //
    //     Lens::Actions& actions = engine->actions();
    //     const auto jump  = actions.define("jump", Lens::ActionKind::Button, "Jump", {Lens::Key::Space, Lens::GamepadButton::A});
    //     const auto moveX = actions.define("move_x", Lens::ActionKind::Axis, "Move sideways",
    //                                       {{Lens::Key::D, +1}, {Lens::Key::A, -1}, {Lens::GamepadAxis::LeftX, +1}});
    //     ...
    //     if (actions.wasPressed(jump)) { ... }
    //     float x = actions.value(moveX);   // -1 (left) to +1 (right)
    //
    // The state of the actions is worked out once at the start of each frame, from the input of that frame: it is the same wherever in the frame you ask.
    // A gamepad button or stick counts from any gamepad that is connected.
    class Actions {
    public:
        // Makes the action known. `description` is what a menu or the list of controls says ("Jump"); `defaults` are the bindings it starts with, which
        // the player may change. Defining a name again gives the handle it had (the first definition stays). What the player's settings file says about
        // the action, if it is read before this call, is used instead of the defaults. An empty name, a null list with a count, or a name that is an
        // action of the other kind gives an invalid handle, and Lens::lastError() says why.
        virtual ActionHandle define(const char* name, ActionKind kind, const char* description, const InputSource* defaults, size_t count) = 0;
        ActionHandle define(const char* name, ActionKind kind, const char* description, std::initializer_list<InputSource> defaults)
        {
            return define(name, kind, description, defaults.begin(), defaults.size());
        }

        [[nodiscard]] virtual ActionHandle find(const char* name) const = 0;
        [[nodiscard]] virtual size_t count() const = 0;
        [[nodiscard]] virtual ActionHandle at(size_t index) const = 0; // in the order they were defined
        [[nodiscard]] virtual const char* name(ActionHandle action) const = 0;        // "" for a handle that finds nothing
        [[nodiscard]] virtual const char* description(ActionHandle action) const = 0;
        [[nodiscard]] virtual ActionKind kind(ActionHandle action) const = 0;

        // The state, as of this frame. A button is down while any of its bindings is held. An axis is the sum of its bindings, from -1 to 1 for keys, buttons
        // and sticks (mouse movement and the wheel add on top and can be more), and counts as down while it is at least half way. For a button, value() is 1
        // or 0. All of them are false and 0 for a handle that finds nothing.
        [[nodiscard]] virtual bool isDown(ActionHandle action) const = 0;
        [[nodiscard]] virtual bool wasPressed(ActionHandle action) const = 0;  // went down since the last frame
        [[nodiscard]] virtual bool wasReleased(ActionHandle action) const = 0;
        [[nodiscard]] virtual float value(ActionHandle action) const = 0;

        // The bindings, in slots from 0. `setBindings` replaces all of them (and says false for an invalid handle); `resetBindings` goes back to the defaults.
        // `bindingName` is the text a menu shows for a slot ("Space", "Pad A", "Left Stick Right"), "" for a slot that is not there.
        [[nodiscard]] virtual size_t bindingCount(ActionHandle action) const = 0;
        [[nodiscard]] virtual InputSource binding(ActionHandle action, size_t slot) const = 0; // a source of type None for a slot that is not there
        virtual bool setBindings(ActionHandle action, const InputSource* sources, size_t count) = 0;
        virtual bool resetBindings(ActionHandle action) = 0;
        [[nodiscard]] virtual const char* bindingName(ActionHandle action, size_t slot) const = 0;

        // Lets the player choose a new binding for a slot: the next key, mouse button or gamepad button that is pressed, or stick that is pushed, takes the
        // place of the one in that slot (a slot past the last adds one). Escape cancels. While it waits, rebinding() is true; the press that ends it is
        // not seen by the actions of that frame. For an axis action the new source keeps the direction of the slot it replaces (a stick pushed left in a
        // slot for "right" moves right when it is pushed left). Returns false for a handle that finds nothing.
        virtual bool startRebind(ActionHandle action, size_t slot) = 0;
        virtual void cancelRebind() = 0;
        [[nodiscard]] virtual bool rebinding() const = 0;

        // Two axes as one direction, no longer than 1 (so going diagonally is not faster): for movement.
        [[nodiscard]] Vec2 vector(ActionHandle horizontal, ActionHandle vertical) const
        {
            const Vec2 direction{value(horizontal), value(vertical)};
            return lengthSquared(direction) > 1.0f ? normalize(direction) : direction;
        }

    protected:
        ~Actions() = default; // owned by the Engine
    };

} // Lens
