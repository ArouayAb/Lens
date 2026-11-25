# Lens

A small game engine, shipped as **one shared library** (`liblens.dylib`, `lens.dll`, `liblens.so`) plus its headers.
You write `main`; Lens gives you a window, a scene, scripts, assets and a renderer through a code-only C++ API.

```cpp
#include <lens/lens.hpp>

int main() {
    auto engine = Lens::Engine::create({.title = "My game"});
    engine->scene().create("Camera").setCamera();
    engine->scene().create("Cube").setMesh(engine->assets().cube());
    engine->run();
}
```

Only `include/` is public and ships with the library; `internal/` is private (its headers are never installed). Everything else (GLFW, EnTT, Vulkan, the renderer) is compiled into the
library and hidden: the library exports three functions (`createEngine`, `version`, `lastError`) and everything else is
reached through abstract interfaces. See "The public API" below.

## Build and run

Requirements: CMake 3.25+, Ninja, the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home) (headers, loader and the
`glslc` shader compiler), a C++20 compiler and [mise](https://mise.jdx.dev). GLFW, the Vulkan Memory Allocator and a few
header-only libraries are downloaded by CMake. `glslc` is only needed to build: the compiled shaders are embedded in the
library. CI (`.github/workflows/ci.yml`) builds Linux, macOS and Windows; only macOS has been verified so far.

```
mise run run        # build and start the demo scene (or: ./build/lens_demo my_scene.json | model.gltf)
mise run game       # play Collector, the sample game
mise run game-dev   # Collector with the developer tools on (overlay, controls in the title bar, settings keys)
mise run textures   # the graphics options testbed: keys 1-8 (textures, vsync, window mode, overlay size, anti-aliasing, lights), F3 overlay, F5/F9 save/load settings
mise run inspect    # list what a scene file contains
mise run headless   # (the lens_offscreen example) render the scene to captures/headless.png without a window
mise run test       # API tests, internal tests and math tests (the picture tests skip without a GPU)
mise run selftest   # resize and close the app by itself, fail on any validation message
mise run capture    # run for a few seconds and save one frame to captures/frame.png
mise run release    # optimized build in build-release/
mise run clean
```

## Layout

```
include/lens/        PUBLIC headers: the only thing users of the library see
  core/                our own math (Vec2, Vec3, Mat4, Quat, Rect, Color, Angle) and plain data types, header-only
  Engine.hpp Scene.hpp Assets.hpp Script.hpp Input.hpp Window.hpp ...   abstract interfaces + inline helpers
  lens.hpp             include this one header to use everything
internal/            PRIVATE implementation, compiled into the shared library with hidden symbols
  engine/              EngineImpl (frame loop), SceneImpl (EnTT), AssetsImpl, scripts, scene files, glTF import, renderer
  platform/            GLFW window, input state, clock, image files (stb)
  rhi/                 the API-neutral rendering interface;  rhi/vulkan/ and rhi/null/ implement it
  backends/            picks the backend (LENS_BACKEND=vulkan|null in the examples)
examples/            programs written against the public API only
  hello/ demo/ offscreen/ inspect/ textures/
games/collector/    Collector, a small game built only on the public API (see its README)
resources/           shaders, sample models/scenes/textures, the overlay font (Roboto Mono, OFL)
tests/               unit (one file per class, mirroring internal/), integration, api (public API only), e2e (the built programs); see docs/testing.md
```

## The public API

Because the library is a binary that users build against with their own compiler, the public headers follow strict rules:

* Public types are **abstract interfaces** (`Engine`, `Scene`, `Assets`, `Window`, `Input`, `Script`) created by the
  library (`Engine::create`) and released through the library (`Ptr<Engine>` does it for you). Memory is always freed by
  the module that allocated it.
* Interface functions use only plain types, Lens' own math types and `const char*`: no `std::string`, `std::vector` or
  exceptions cross the boundary. Convenience overloads that use them are inline in the headers and compile on the user's side.
* A failing call returns `false`, `nullptr` or an invalid handle, and `Lens::lastError()` says why.
  `Engine::create` is the one inline helper that throws a `Lens::Error`.
* A script is the user's own class (`Lens::Script`). The library only calls its virtual functions and destroys it through
  `Script::destroy()`, so it is freed by the user's module.
* Build-time checks: every public header must compile on its own and must not include a third-party header.

Install: `cmake --install build --prefix <dir>` puts `liblens.*`, the headers and a CMake package in `<dir>`;
users then `find_package(Lens)` and link `Lens::lens`, or simply link the library file.
Known limit for now: the library still links the Vulkan loader (`libvulkan`) at build time, so it must be present on the user's machine.

Making things move (scenes, scripts): see `docs/scripting.md`. The math types and the coordinate conventions:
see `docs/conventions.md`.

Decisions taken while building the proof of concept are collected in `docs/poc-decisions.md`.
