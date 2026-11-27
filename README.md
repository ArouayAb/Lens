# Lens

A small game engine, shipped as **one shared library** (`liblens.dylib`, `lens.dll`, `liblens.so`) plus its headers.
You write the parts of the game that are yours; **the engine runs the program**: the window, the graphics, the settings, the command line and the frame loop are
its job, like in Unity or Unreal. A whole game can be this:

```cpp
// spinner.cpp: the behaviour of one kind of thing in the game
#include <lens/lens.hpp>

class Spinner final : public Lens::Entity {
public:
    void onUpdate() override { transform().rotation = Lens::Quat::angleAxis(Lens::Angle::radians(static_cast<float>(time())), Lens::Vec3::unitY()); }
};
LENS_ENTITY(Spinner);   // the engine finds the class by itself: a scene file can now say { "type": "Spinner" }
```

```json
// lens.json: what the program is
{ "title": "My game", "startupScene": "start.json" }
```

```cmake
lens_add_game(mygame SOURCES spinner.cpp PROJECT lens.json)   # no main() anywhere
```

(`examples/hello` is exactly this.) Logic that belongs to no entity (rules, score, the level) goes in one `Lens::Game`. Prefer to write `main` yourself? The library is the same:
`Lens::Engine::create({.window = {.title = "My game"}})`, `scene().create(...)`, `engine->run()`. See `docs/entities.md`.

Only `include/` is public and ships with the library; `internal/` is private (its headers are never installed). Everything else (GLFW, EnTT, Jolt Physics, miniaudio, Vulkan, the renderer) is compiled into the
library and hidden: the library exports a handful of functions (`createEngine`, `runApplication`, `registerEntityType`, `registerGameType`, `version`, `lastError`, the settings file functions)
and everything else is reached through abstract interfaces. See "The public API" below.

**New to Lens? Read the [User Guide](docs/guide/README.md)**: a quick start, the concepts, one chapter per system, and a tutorial game.

## Build and run

Requirements: CMake 3.25+, Ninja, the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home) (headers, loader and the
`glslc` shader compiler), a C++20 compiler and [mise](https://mise.jdx.dev). GLFW, the Vulkan Memory Allocator and a few
header-only libraries are downloaded by CMake. `glslc` is only needed to build: the compiled shaders are embedded in the
library. CI (`.github/workflows/ci.yml`) builds Linux, macOS and Windows; only macOS has been verified so far.

```
mise run run        # build and start the demo scene (or: ./build/lens_demo my_scene.json | model.gltf; every program takes --help)
mise run game       # play Collector, the sample game (mise run game -- --devtools: with the overlay and the controls in the title bar)
mise run test       # every test; mise run test unit (or integration, api, e2e, checks, window) runs one layer
mise run clean
mise tasks          # all of them (presets are in CMakePresets.json, Python tools in tools/)
```

The other programs are built next to the demo: `./build/lens_textures` (the graphics options testbed: keys 1-8, F3 overlay, F5/F9 save/load settings),
`./build/lens_inspect scene.json` (lists what a scene file contains) and `./build/lens_offscreen --output a.png` (renders without a window).
`cmake --workflow --preset release` builds and tests an optimised build in `build-release/`.

## Layout

```
include/lens/        PUBLIC headers: the only thing users of the library see
  core/                our own math (Vec2, Vec3, Mat4, Quat, Rect, Color, Angle) and plain data types, header-only
  Engine.hpp Scene.hpp Assets.hpp Input.hpp Window.hpp ...   abstract interfaces + inline helpers
  Entity.hpp Game.hpp Application.hpp   the classes you derive from (LENS_ENTITY, LENS_GAME) and runApplication
  lens.hpp             include this one header to use everything
internal/            PRIVATE implementation, compiled into the shared library with hidden symbols
  engine/              EngineImpl (the public face), Bootstrap (startup order), SettingsController, DeveloperTools, StatsRecorder, FrameLoop,
                       Application (the whole life of a game), CommandLine, ProjectConfig, EntitySystem (entity types, per-frame hooks),
                       SceneImpl (EnTT), AssetsImpl, scene files, glTF import, renderer
  platform/            GLFW window, input state, clock, image files (stb)
  rhi/                 the API-neutral rendering interface;  rhi/vulkan/ and rhi/null/ implement it
  backends/            makes the graphics device and picks the backend (Vulkan, with a fallback to null, or what was asked for)
examples/            programs written against the public API only
  hello/ demo/ textures/ (engine-run games, no main) offscreen/ inspect/ (tools with a main of their own)
games/collector/    Collector, a small game built only on the public API (see its README)
resources/           shaders, sample models/scenes/textures, the overlay font (Roboto Mono, OFL)
cmake/               the build, in parts: Dependencies (what is fetched, and at which version), Shaders (compiled and embedded), Install, LensGame (installed
                     with the package), LensTesting; the version is written once, in include/lens/Api.hpp. CMakePresets.json: debug, release, sanitize
tools/               Python scripts that generate sample files (see tools/README.md)
tests/               unit (one file per class, mirroring internal/), integration, api (public API only), e2e (the built programs); see docs/testing.md
```

## The public API

Because the library is a binary that users build against with their own compiler, the public headers follow strict rules:

* Public types are **abstract interfaces** (`Engine`, `Scene`, `Assets`, `Window`, `Input`) created by the
  library (`Engine::create`) and released through the library (`Ptr<Engine>` does it for you). Memory is always freed by
  the module that allocated it.
* Interface functions use only plain types, Lens' own math types and `const char*`: no `std::string`, `std::vector` or
  exceptions cross the boundary. Convenience overloads that use them are inline in the headers and compile on the user's side.
* A failing call returns `false`, `nullptr` or an invalid handle, and `Lens::lastError()` says why.
  `Engine::create` is the one inline helper that throws a `Lens::Error`.
* An entity (`Lens::Entity`) and a game (`Lens::Game`) are the user's own classes. The library only calls their virtual functions and releases them through
  `release()`, so they are freed by the user's module. The macros `LENS_ENTITY` and `LENS_GAME` register them while the program starts.
* Build-time checks: every public header must compile on its own and must not include a third-party header.

Assets: handles are checked, loads are shared, and what you make you release (see `docs/assets.md`).

Threads: every call into Lens comes from the thread that created the engine (see `docs/threading.md`).

Install: `cmake --install build --prefix <dir>` puts `liblens.*`, the headers and a CMake package in `<dir>`;
users then `find_package(Lens)` and use `lens_add_game` (or link `Lens::lens` for their own `main`), or simply link the library file.
Known limit for now: the library still links the Vulkan loader (`libvulkan`) at build time, so it must be present on the user's machine.

Making things move (scenes, entities, the game, the project file): see `docs/entities.md`. The math types and the coordinate conventions:
see `docs/conventions.md`.

Decisions taken while building the proof of concept are collected in `docs/poc-decisions.md`.
