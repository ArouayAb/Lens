# Input: keys, mouse, gamepads and actions

There are two ways to read what the player does. **`Input`** says which key, mouse button or gamepad button is down right now. **`Actions`** say what the player wants
to do ("jump", "move left and right") and let the player choose which keys and buttons do it. Games should use actions for everything the player does, and `Input` for
the rest (the position of the cursor, a developer's shortcut). Both are read from the thread that made the engine (see `threading.md`).

## Input

`engine->input()` (in an `Entity`: `input()`):
- **Keys:** `isDown`, `wasPressed`, `wasReleased` for every `Key` (letters, digits, F1 to F24, the arrows, punctuation by its place on a US keyboard, the number pad, the
  modifiers, Caps Lock and so on). "Pressed" and "released" are true for the frame the key went down or came up; the key repeat of the operating system does not count.
- **Mouse:** the same for `MouseButton` (left, right, middle and the two side buttons), `mousePosition()`, `mouseDelta()` and `scrollDelta()`.
  `Window::setCursorCaptured(true)` hides the cursor and gives unlimited movement, for mouse-look.
- **Gamepads:** up to 4, in slots from 0 that a pad keeps while it is plugged in. `gamepadConnected(pad)`, `gamepadCount()`, `isDown/wasPressed/wasReleased(GamepadButton, pad)`
  and `axis(GamepadAxis, pad)`. The buttons are named as on an Xbox controller (`A B X Y LeftBumper RightBumper Back Start Guide LeftThumb RightThumb`, the d-pad); other pads are
  mapped to that layout by GLFW's database of controllers, so `A` is the bottom button of the four on the right on any of them. A controller GLFW does not know is not seen.
  A stick goes from -1 to 1: -1 is left, and -1 on a vertical axis is **up** (the way a position on the screen goes). Triggers go from 0 to 1.
- **The dead zone:** a stick that does not rest quite at the middle would drift. `settings().input.gamepadDeadZone` (0.15 by default, at most 0.9) is how far from the middle
  counts as nothing; the rest of the way is stretched, so full still gives 1.
- **Without hardware:** `engine->inputSink()` takes the same events a window gives (`keyEvent`, `gamepadButtonEvent`, `gamepadAxisEvent`, `gamepadEvent` for plugging in and
  out, ...), for tests, replays and remote control.

## Actions

```cpp
Lens::Actions& actions = engine->actions();
const auto jump  = actions.define("jump", Lens::ActionKind::Button, "Jump", {Lens::Key::Space, Lens::GamepadButton::A});
const auto moveX = actions.define("move_x", Lens::ActionKind::Axis, "Move sideways",
                                  {{Lens::Key::D, +1}, {Lens::Key::A, -1}, {Lens::GamepadAxis::LeftX, +1}});
const auto look  = actions.define("look_x", Lens::ActionKind::Axis, "Look", {{Lens::MouseAxis::MoveX, 1}, {Lens::GamepadAxis::RightX, 1}});

if (actions.wasPressed(jump)) { ... }
const float x = actions.value(moveX);              // -1 to 1
const Lens::Vec2 direction = actions.vector(moveX, moveY);   // two axes as one direction, never longer than 1
```

- **A button** is down while any of its bindings is held. **An axis** adds up its bindings (keys, buttons and sticks together stay within -1 to 1, so a key and the d-pad
  pressed together are not twice as fast; the mouse adds on top and can be more, because it is a distance) and counts as down from half way. A binding's `scale` is what it
  adds when pressed all the way: +1 for one way, -1 for the other. A trigger or the wheel can also be bound to a button: it is down from half way.
- **Mouse axes** (`MouseAxis::MoveX`, `MoveY`, `Scroll`) give the pixels moved since the last frame times `settings().input.mouseSensitivity` (from 0.05 to 20), and
  `invertY` turns `MoveY` over. A gamepad button or stick counts from **any** connected pad.
- **When the state is worked out:** once, at the start of each frame (`beginFrame`), from everything that came in since. It is the same wherever in the frame you ask, and
  before the first frame everything is false. A key pressed and let go inside one frame is still "pressed" and "released".
- **Defining twice** gives the same handle (the first definition stays); defining a name as the other kind, or with no name, fails with a reason in `lastError()`.
  Define actions once when the game starts (`Game::onStart`, an `Entity`'s `onStart`).
- **Entities** read them with `actions()`.

### The player's choices

The defaults are the game's; the player may change them, and the engine keeps the changes in the settings file:
- `bindingCount`, `binding(action, slot)` and `bindingName(action, slot)` ("Space", "Pad A", "Left Stick Right", "Mouse Left") are what an options menu shows;
  `setBindings` replaces the list, `resetBindings` goes back to the defaults.
- **Rebinding:** `startRebind(action, slot)` waits for the next key, mouse button or gamepad button pressed, or stick pushed far enough, and binds it to that slot (a slot
  past the last adds one). Escape cancels. The press that chose is not seen by any action in that frame (what is held is held, but nothing counts as pressed). A stick that
  is held when it starts has to come back to the middle first. For an axis the new source keeps the direction of the slot: a key keeps its sign, and a stick pushed left in
  the slot for "right" gets a scale of -1, so that pushing it left moves right. `rebinding()` says whether it is waiting; `cancelRebind()` stops it.
- **The settings file** has an `"input"` section: `mouseSensitivity`, `invertY`, `gamepadDeadZone` and `"bindings"`, the actions whose bindings differ from the game's defaults:

  ```json
  "input": {
    "mouseSensitivity": 1.0, "invertY": false, "gamepadDeadZone": 0.15,
    "bindings": { "jump": ["key:J", "pad:B"], "move_x": ["key:D+", "key:A-", "padaxis:LeftX+"] }
  }
  ```
  A binding is `kind:Name` (`key`, `mouse`, `mouseaxis`, `pad`, `padaxis`) and, for an axis, a direction: `+`, `-` or `*2.5`. Only the differences are written, so a game that
  changes a default is not held to the old one by an old file. The file is read when the engine starts, before the game defines its actions: what it says waits until the
  action is defined, and wins over the defaults then. Bindings for actions the game does not have (yet) are kept and written back. A binding that names nothing is skipped.
- **The list of controls** of the developer tools (the window title and the overlay) is made from the actions that have a description: "A D move sideways", "R / Pad Y new round".
  `Engine::setControlHints` still adds hints for what is not an action (Collector's settings keys).

## Not done, on purpose

Text input (typing, with the keyboard layout and input methods, for text fields and chat), key combinations as one binding (Ctrl+S), more than one source needed at once,
vibration, a touch screen, and defining actions in `lens.json` (it would fit: the project file already carries settings; it would sit on top of this API).
