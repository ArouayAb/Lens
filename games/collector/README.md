# Collector

A small game written only against the public Lens API (`<lens/lens.hpp>` and the Lens shared library). It exists to
check that the engine is usable by someone who is not the engine, and as an example of how to structure a game.

**Play:** collect every coin before the time runs out, and keep away from the red cubes (three lives).
`W A S D` or the arrow keys move, `R` starts a new round (with the next level), `Escape` quits. The status line is in the
window title, because Lens has no text rendering yet.

```
mise run game                       # build and play
./build/games/collector/lens_collector --seed 7
./build/games/collector/lens_collector --assets ""     # no asset folder: a plain generated floor
./build/games/collector/lens_collector --headless --frames 5 --screenshot captures/collector.png
```

## Structure

```
logic/    plain C++, no engine: knows nothing about Lens except the header-only math types
  Rules      score, lives, time, win/lose. Told what happened, decides what it means.
  Level      builds a level (coin and hazard positions) from a seed; same seed, same level
  Collision  circle overlap on the ground plane, arena clamping, ping-pong
  Random     small deterministic generator
  Hud        turns the rules into the status text
game/     everything that talks to the engine
  Palette    the meshes and materials, created once; the floor texture comes from assets/floor.jpg
  Behaviours scripts: PlayerController, Spinner, Patrol, ChaseCamera (one job each, no game rules)
  World      the entities of one round; builds them from a LevelLayout, removes them again
  Game       each frame: watches the world for events, tells the rules, shows the result; R and Escape
assets/   floor.jpg, a CC0 texture from ambientCG (see LICENSE.md); a game that ships puts such files next to its executable
main.cpp  options and the Lens::Engine::run loop
tests/    the logic with plain numbers; the game on a headless engine with the null backend (no GPU, no window)
```

Ideas behind the split:

* **Rules do not know entities, and entities do not know rules.** `Game` is the only place that connects them, so each
  part can be changed or tested alone. The rules are tested with plain numbers; the game is tested on an engine without
  a window by moving the player onto a coin and calling `update`.
* **Scripts do one thing each** (move, spin, patrol, follow) and never decide whether something counts.
* **Behaviour depends on time only where it can**: hazards are a pure function of time (`HazardPath::positionAt`), so
  the world can place them correctly before the first frame and a test can predict them.
* **Frame-rate independence**: movement uses `deltaTime`, and smoothing uses `1 - exp(-rate * dt)`. Very long frames
  are capped, so dragging the window does not teleport anything or burn the timer.
* **Ownership is explicit**: the engine outlives the game; `World` removes its entities on destruction; the player's
  script is reached through the reference `Scene::addScript<T>` returns, only to enable or disable it.
