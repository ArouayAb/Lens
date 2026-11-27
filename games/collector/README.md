# Collector

A small game written only against the public Lens API (`<lens/lens.hpp>` and the Lens shared library). It exists to
check that the engine is usable by someone who is not the engine, and as an example of how to structure a game.

**Play:** collect every coin before the time runs out, and keep away from the red cubes (three lives).
`W A S D` or the arrow keys move, `R` starts a new round (with the next level), `Escape` quits. On a gamepad the left stick or the d-pad moves, `Y`
starts a new round and `Back` quits. These are the game's *actions* (`game/Controls`), so the player can change them: the choices go in the settings file (see `docs/input.md`). The coins, lives and time are on a bar
across the top of the screen (the engine's canvas, see `docs/canvas.md`), and at the end of a round the result and what to press are in the middle. What a
settings key did is written at the bottom left for a few seconds, and on the console.

**Developer tools** are off unless you start with `--devtools` (or set `"developer": {"enabled": true}` in the settings file). While they are on the engine
shows the overlay, adds the list of the game's controls to the end of the window title and lists them in the overlay, and these settings keys work
(they are the game's own code, `game/SettingsKeys.cpp`; the engine only provides apply, limit, save and load of its settings):

| Key | What |
|---|---|
| `3` | vsync: cycles through the modes this machine offers (macOS: off, on) |
| `4` | window mode: windowed, borderless, fullscreen (on macOS the system's own full screen, the same as the green button of the window) |
| `5` | anisotropy ceiling for every texture: 1, 4, 16 |
| `6` | size of the overlay text: 0.75x, 1x, 1.5x, 2x |
| `7` | anti-aliasing (MSAA): cycles through the sample counts the GPU supports (1, 2, 4, 8) |
| `1` | shadows of the sun: off, low, medium, high |
| `2` | HDR on or off (off: light above 1 is cut off, like before HDR; exposure and tone mapping then do nothing) |
| `F6` | the sky (image-based lighting) on or off: on, the sky lights things from all around, shiny things reflect it and it is the background; off, the ambient colour and a plain background |
| `8` | exposure in stops: -2, -1, 0, +1, +2 |
| `0` | tone mapping: ACES, Reinhard, Neutral, linear (cut off at 1, for comparing) |
| `9` | the debug shapes: the circles that decide what touches what, and the arena's bounds (drawn with the engine's `debug()`) |
| `F4` | ambient occlusion on or off (the ambient light is dimmer in creases, under things and where the coins and crates touch the floor) |
| `F2` | global illumination on or off (light bounces off what is on the screen: the glowing coins tint the floor, a red cube the ground next to it; it needs a few frames to settle) |
| `F8` | temporal anti-aliasing on or off (the frames are blended, so edges are smooth; things that move are followed) |
| `F10` | motion blur on or off (moving things and a moving camera smear along their movement) |
| `F11` | reflections in screen space on or off (shiny things show what is on the screen) |
| `F12` | the fog of the arena on or off (a haze that softens the far side; it is a part of the world, so it is not in the settings file, and a new round keeps what you chose) |
| `F5` / `F9` | save / load the settings (`collector_settings.json` in your user settings folder, which the engine reads at start) |
| `F3` | shows or hides the overlay (the one key the engine handles itself; only while developer tools are on) |

What a key did is printed in the terminal ("Vsync: off"). The window must have the keyboard focus: click it first if you started the game from a terminal.

```
mise run game                       # build and play
./build/games/collector/lens_collector --msaa 4        # anti-aliasing from the start
./build/games/collector/lens_collector --devtools      # overlay, controls in the title bar, settings keys
./build/games/collector/lens_collector --seed 7
./build/games/collector/lens_collector --async-load     # reads the pictures and models in the background, with a loading screen (Lens::Assets::loadModelAsync)
./build/games/collector/lens_collector --selftest         # presses the settings keys by itself and exits
./build/games/collector/lens_collector --assets ""     # no asset folder: a plain floor, plain walls and cubes
./build/games/collector/lens_collector --headless --frames 5 --screenshot captures/collector.png
./build/games/collector/lens_collector --help          # the options of the engine (every Lens program has them), then Collector's own
```

Collector has no `main()`: the engine runs it. `lens.json` is its project file, `entry.cpp` is the one line that makes the engine find the game (`LENS_GAME`), and
`game/CollectorGame.cpp` is the `Lens::Game` that handles Collector's own options (`--seed`, `--assets`, `--selftest`), builds the world when the engine is ready and
moves it every frame. The window, the settings file, `--frames`, `--screenshot`, `--headless` and the rest are the engine's.

## Structure

```
logic/    plain C++, no engine: knows nothing about Lens except the header-only math types
  Rules      score, lives, time, win/lose. Told what happened, decides what it means.
  Level      builds a level (coin and hazard positions) from a seed; same seed, same level
  Collision  ground-plane helpers (positions, ping-pong). What touches what is the engine's: colliders and Physics (docs/physics.md)
  Random     small deterministic generator
  Hud        turns the rules into what is on the screen (the bar, the result, the notice) and into the status text
game/     everything that talks to the engine
  Palette    the meshes and materials, created once; the floor and wall materials (colour, normal, roughness, occlusion pictures) and the models of the coin, hazard and player come from assets/
  Layers      the groups of colliders (player, wall, coin, hazard, crate)
  Controls    the actions of the game (move_x, move_y, restart, quit) with their default keys and gamepad inputs
  Behaviours (Entity classes): PlayerController, Spinner, Patrol, ChaseCamera (one job each, no game rules)
  World      the entities of one round; builds them from a LevelLayout, removes them again
  Round       each frame: watches the world for events, tells the rules, shows the result; R and Escape
  SettingsKeys  the keys 3, 4, 5, F5, F9 that change the engine settings (the engine owns the settings file)
  CollectorGame the Lens::Game: Collector's options, builds the Round when the engine is ready, moves it every frame, the self-test
assets/   models/ (coin, hazard, player as .glb) and textures/ (floor and wall maps), all CC0 (see LICENSE.md), rebuilt by tools/make_collector_assets.py;
          a game that ships puts such files next to its executable
lens.json the project file: the title (the engine does the rest)
entry.cpp LENS_GAME(Collector::CollectorGame): how the engine finds the game
tests/    the logic with plain numbers; the game on a headless engine with the null backend (no GPU, no window)
```

Ideas behind the split:

* **Rules do not know entities, and entities do not know rules.** `Round` is the only place that connects them, so each
  part can be changed or tested alone. The rules are tested with plain numbers; the game is tested on an engine without
  a window by moving the player onto a coin and calling `update`.
* **Entity classes do one thing each** (move, spin, patrol, follow) and never decide whether something counts.
* **Behaviour depends on time only where it can**: hazards are a pure function of time (`HazardPath::positionAt`), so
  the world can place them correctly before the first frame and a test can predict them.
* **Frame-rate independence**: movement uses `deltaTime`, and smoothing uses `1 - exp(-rate * dt)`. Very long frames
  are capped, so dragging the window does not teleport anything or burn the timer.
* **Ownership is explicit**: the engine outlives the game (it releases the game first); `World` removes its entities on destruction; the player's
  controller is reached through the reference `Scene::attach<T>` returns, only to enable or disable it.
