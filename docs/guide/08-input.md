# 8. Input and actions

There are two ways to read what the player does:

* **`Input`** says which key, mouse button or gamepad button is down *right now*.
* **`Actions`** say what the player *wants to do* ("jump", "move left and right") and let the player choose which keys and buttons do it.

**Use actions for everything the player does** in your game, and `Input` for the rest (the position of the cursor, a developer shortcut). Both are read from the engine thread.
In an entity: `input()` and `actions()`. From the engine: `engine->input()` and `engine->actions()`.

## Input: keys, mouse and gamepads

```cpp
const Lens::Input& in = input();

if (in.isDown(Lens::Key::W)) { /* held right now */ }
if (in.wasPressed(Lens::Key::Space)) { /* went down this frame */ }
if (in.wasReleased(Lens::Key::Space)) { /* came up this frame */ }
```

* **Keys:** `isDown`, `wasPressed`, `wasReleased` for every `Key`: letters (`A`..`Z`), digits (`Num0`..`Num9`), `F1`..`F24`, `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, the arrows
  (`Left`, `Right`, `Up`, `Down`), modifiers (`LeftShift`, `LeftControl`, ...), punctuation **by its place on a US keyboard** (`Minus`, `Comma`, `GraveAccent`, ...), the number pad (`Kp0`...) and
  so on. Pressed and released are true for the **frame** the key went down or came up; the operating system's key repeat does not count.
* **Mouse:** the same for `MouseButton` (`Left`, `Right`, `Middle`, `Extra1`, `Extra2`), plus `mousePosition()` (window pixels), `mouseDelta()` (movement since the last frame) and `scrollDelta()`.
  `engine->window()->setCursorCaptured(true)` hides the cursor and gives unlimited movement, for mouse-look.
* **Gamepads:** up to 4 (`Lens::maxGamepads`), in slots from 0 that a pad keeps while it is plugged in. `gamepadConnected(pad)`, `gamepadCount()`, `isDown/wasPressed/wasReleased(GamepadButton, pad)`
  and `axis(GamepadAxis, pad)`. The buttons are named as on an Xbox controller (`A B X Y LeftBumper RightBumper Back Start Guide LeftThumb RightThumb DpadUp ...`); other pads are mapped to that layout, so
  `A` is the bottom button of the four on the right on any pad. A stick goes from -1 to 1: -1 is left, and -1 on a vertical axis is **up** (the way a position on the screen goes). Triggers go from 0 to 1.
* **The dead zone:** a stick that does not rest exactly in the middle would drift. `settings().input.gamepadDeadZone` (0.15 by default, at most 0.9) is how far from the middle counts as nothing; the
  rest of the way is stretched so full still gives 1.
* **Without hardware:** `engine->inputSink()` takes the same events a window gives (`keyEvent`, `mouseButtonEvent`, `cursorEvent`, `scrollEvent`, `gamepadEvent`, `gamepadButtonEvent`,
  `gamepadAxisEvent`), for tests, replays and remote control.

Mouse coordinates are in **window pixels** with the origin at the top left. For the canvas's units (screen units), divide by `window()->contentScale()` (2 on a Retina screen).

## Actions

Define your actions once, when the game starts, with their default bindings:

```cpp
void onStart(Lens::Engine& engine, const Lens::GameInfo&) override
{
    Lens::Actions& actions = engine.actions();

    jump_  = actions.define("jump", Lens::ActionKind::Button, "Jump", {Lens::Key::Space, Lens::GamepadButton::A});
    moveX_ = actions.define("move_x", Lens::ActionKind::Axis, "Move sideways",
                            {{Lens::Key::D, +1}, {Lens::Key::A, -1}, {Lens::GamepadAxis::LeftX, +1}});
    moveY_ = actions.define("move_y", Lens::ActionKind::Axis, "Move forward and back",
                            {{Lens::Key::S, +1}, {Lens::Key::W, -1}, {Lens::GamepadAxis::LeftY, +1}});
    lookX_ = actions.define("look_x", Lens::ActionKind::Axis, "Look", {{Lens::MouseAxis::MoveX, 1}, {Lens::GamepadAxis::RightX, 1}});
}
```

`define(name, kind, description, defaults)`: the **description** is what menus and the list of controls show ("Jump"); the **defaults** are the bindings the action starts with, which
the player may change. Then ask in any entity or in the game:

```cpp
if (actions.wasPressed(jump_)) { /* jump */ }
float x = actions.value(moveX_);                                   // -1 to 1
Lens::Vec2 direction = actions.vector(moveX_, moveY_);             // two axes as one direction, never longer than 1
```

Each source converts to an `InputSource` implicitly, so a list of bindings reads `{Lens::Key::Space, Lens::GamepadButton::A}`. For an **axis**, the second number is the `scale`: what the
source adds when it is pressed all the way: `+1` for the positive side, `-1` for the negative one. (That is why `{Key::A, -1}` moves left.)

### How the values are worked out

| Kind | Rule |
|---|---|
| **Button** | down while *any* of its bindings is held. `value()` is 1 or 0. |
| **Axis** | adds up its bindings. Keys, buttons and sticks together stay within -1 to 1 (a key and the d-pad held together are not twice as fast). The mouse adds on top and can exceed 1, because it is a distance. An axis counts as *down* when it is at least halfway. |

* A trigger or the mouse wheel can also be bound to a button: it is down from halfway.
* **Mouse axes** (`MouseAxis::MoveX`, `MoveY`, `Scroll`) give the pixels moved since the last frame times `settings().input.mouseSensitivity` (0.05 to 20); `invertY` flips `MoveY`.
* A gamepad button or stick counts from **any** connected pad.
* **When it is worked out:** once, at the start of each frame, from everything that came in since. It is the same wherever in the frame you ask. Before the first frame everything is false.
  A key pressed and let go inside one frame is still "pressed" and "released".
* **Defining twice** gives the same handle (the first definition stays). An empty name, or a name already used as the other kind, fails with a reason in `lastError()`.

Other calls: `find(name)`, `count()`, `at(index)`, `name(a)`, `description(a)`, `kind(a)`, `isDown`, `wasPressed`, `wasReleased`, `value`.

### Moving a character with actions

```cpp
void onUpdate() override
{
    const Lens::Vec2 direction = actions().vector(moveX_, moveY_);          // moveX_ and moveY_ are handles you got in Game::onStart
    const float speed = 4.0f;
    const float dt = static_cast<float>(deltaTime());
    physics().move(id(), {direction.x * speed * dt, 0.0f, direction.y * speed * dt}, nullptr);
}
```

Hand the handles to your entities when you create them (for example `scene.spawn<Player>("Player", moveX, moveY)`), or look them up with `actions().find("move_x")`.

## The player's choices: rebinding

The defaults are the game's; the player may change them, and the engine keeps the changes in the settings file. For an options menu:

```cpp
actions.bindingCount(jump);               // how many bindings
actions.bindingName(jump, 0);             // "Space", "Pad A", "Left Stick Right", "Mouse Left" ... what to show in the menu
actions.binding(jump, 0);                 // an InputSource
actions.setBindings(jump, sources, n);    // replace the list
actions.resetBindings(jump);              // back to the defaults

actions.startRebind(jump, 0);             // wait for the next key / mouse button / pad button / stick push and bind it to slot 0
actions.rebinding();                      // true while waiting
actions.cancelRebind();                   // (Escape also cancels)
```

* A slot past the last adds a new binding.
* The press that chose is **not seen** by any action in that frame (so choosing "Space" does not also jump).
* A stick that is held when rebinding starts has to come back to the middle first.
* For an axis, the new source **keeps the direction of the slot**: a key keeps its sign, and a stick pushed left in a slot for "right" gets a scale of -1, so pushing it left moves right.
* Reading while `rebinding()` is true is fine; draw "Press a key..." on the canvas.

### What is saved

The settings file has an `"input"` section. Only the **differences** from the game's defaults are written, so a game that changes a default is not held to an old file:

```json
"input": {
  "mouseSensitivity": 1.0, "invertY": false, "gamepadDeadZone": 0.15,
  "bindings": { "jump": ["key:J", "pad:B"], "move_x": ["key:D+", "key:A-", "padaxis:LeftX+"] }
}
```

A binding is `kind:Name` (`key`, `mouse`, `mouseaxis`, `pad`, `padaxis`) and, for an axis, a direction: `+`, `-` or `*2.5`. The file is read when the engine starts, before your game defines its
actions: what it says waits until the action is defined, and then wins over the defaults. Bindings for actions the game does not have are kept and written back.

### The list of controls

The developer tools show the game's controls ("A D  move sideways") in the window title and the overlay. They are made from the actions that have a **description**. Controls that are not actions
can be added with `engine->setControlHints({{"F5", "save settings"}, {"F9", "load settings"}})`.

## Not done yet

Text input (typing with the keyboard layout and input methods, for text fields), key combinations as one binding (Ctrl+S), several sources needed at once, controller vibration, touch screens,
and defining actions in `lens.json`.
