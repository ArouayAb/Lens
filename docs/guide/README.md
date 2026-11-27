# Lens User Guide

Lens is a small game engine in C++20. It ships as **one shared library** plus its headers. You write the parts of the game that are yours
(behaviours, rules, scenes); **the engine runs the program**: the window, the graphics, the settings, the command line and the frame loop.

This guide is for people who **use** Lens to make a game. It does not explain how the engine is built inside (for that, see the notes in
[`docs/`](../), such as `poc-decisions.md`), and it assumes you are a programmer but not that you know graphics or Vulkan.

## Read in this order

| # | Chapter | You learn |
|---|---|---|
| 1 | [Quick start](01-quick-start.md) | Build Lens, make a project, see a spinning cube in a window. About 15 minutes. |
| 2 | [Core concepts](02-concepts.md) | How a Lens program is organised, what an engine, scene, entity and handle are, how errors and threads work. |
| 3 | [Projects, building and the command line](03-projects-and-building.md) | `lens.json`, CMake, the options every program understands, writing your own `main`, installing. |
| 4 | [Scenes and scene files](04-scenes.md) | Putting things in the world with JSON: entities, cameras, lights, materials, models, hierarchy. |
| 5 | [Entities and the game](05-entities-and-game.md) | Writing behaviour in C++: `Entity`, `Game`, hooks, properties, creating and destroying things. |
| 6 | [Math and conventions](06-math.md) | The coordinate system and the math types (`Vec3`, `Quat`, `Angle`, `Mat4`, `Color`, `Rect`). |
| 7 | [Assets, materials and lighting](07-assets-and-graphics.md) | Meshes, textures, materials, models, fonts, skies, lights, shadows, HDR. |
| 8 | [Input and actions](08-input.md) | Keyboard, mouse, gamepads, and actions the player can rebind. |
| 9 | [Physics](09-physics.md) | Colliders, ray casts, a character that slides along walls, trigger events, rigid bodies. |
| 10 | [Audio](10-audio.md) | Sounds, voices, 3D sound, music, sounds on entities. |
| 11 | [Text and HUD: the canvas](11-canvas.md) | Drawing scores, bars and menus on top of the game. |
| 12 | [Settings](12-settings.md) | What the player can change, applying, limits, the settings file. |
| 13 | [Debugging, tools and testing](13-debugging-and-testing.md) | Overlay, statistics, debug drawing, headless runs, screenshots, logging, tests. |
| 14 | [Tutorial: Coin Dash](14-tutorial-coin-dash.md) | A complete small game, built step by step with everything above. |
| 15 | [Reference and troubleshooting](15-reference.md) | Cheat sheet of the API, scene file keys, and answers to common problems. |

If you only have ten minutes: read chapters 1 and 2, then skim chapter 5.
If you learn best by example: do chapter 1, then chapter 14, and come back to the others when you want to know more.

## Conventions used in this guide

* Everything is in the namespace `Lens`. Examples write `Lens::` in full; in your own code you can put `using namespace Lens;` in a `.cpp` file.
* `#include <lens/lens.hpp>` gives you the whole public API. Every header also compiles on its own (`<lens/Scene.hpp>`, ...).
* Code in this guide is meant to compile. The chapters point at the header that defines each thing (`include/lens/*.hpp`); the comments in
  those headers are the most detailed reference there is.
* "The engine thread" means the thread that created the engine. All calls into Lens must come from it (see [Core concepts](02-concepts.md#threads)).

## What state is Lens in?

Lens is version 0.2.0, young, and under active development. Be aware of these facts before you start:

* **macOS (Apple Silicon) is the only platform that has been built and verified.** Linux and Windows are supported in the build files and CI but have never been built;
  Windows is a tracked, low-priority goal.
* The graphics backend is **Vulkan** (through MoltenVK on macOS). The Vulkan loader must be installed on the machine that runs a game.
* The public API can still change between versions. There is not yet a versioning policy.
* Things Lens deliberately does not do yet are listed at the end of the chapters they belong to (for example joints in physics, audio effects, text input).
  The [roadmap](../roadmap.md) says what is next.

## Other places to look

| Where | What |
|---|---|
| `include/lens/*.hpp` | The public headers. Every function is commented. This is the API reference. |
| [`docs/guide/examples/coin-dash/`](examples/coin-dash/) | The finished tutorial game (chapter 14): builds against an installed Lens with `find_package(Lens)`. |
| `examples/hello` | The smallest game: one entity class, one scene, one project file. |
| `examples/demo`, `examples/textures` | Small windowed programs written on the same model. |
| `games/collector/` | **Collector**, a complete small game written only against the public API (it has its own README). |
| `docs/*.md` | Developer notes about each area (more detail on why, and how it works inside). |
