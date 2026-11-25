# Lens

A small Vulkan rendering engine, built as a learning project.

## Build and run

Requirements: CMake 3.25+, Ninja, the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home), a C++20 compiler and
[mise](https://mise.jdx.dev). GLFW, the Vulkan Memory Allocator and a few header-only libraries are downloaded by CMake.

```
mise run run        # build and start the demo scene (or: ./build/lens my_scene.json | model.gltf)
mise run inspect    # list what a scene file contains
mise run headless   # render the scene to captures/headless.png without a window
mise run test       # unit tests against the null backend, no GPU needed
mise run selftest   # resize and close the app by itself, fail on any validation message
mise run capture    # run for a few seconds and save one frame to captures/frame.png
mise run release    # optimized build in build-release/
mise run clean
```

## Layout

```
include/lens/<module>/   public headers      src/<module>/   implementation
  core/        our own math (Vec2, Vec3, Mat4, Quat, Rect, Color, Angle) and plain data types. Depends on nothing.
  platform/    window, keyboard and mouse, clock, image files (GLFW, stb). Knows nothing about graphics APIs
  rhi/         the API-neutral rendering interface (buffers, pipelines, command lists, render targets)
  rhi/vulkan/  Vulkan implementation of the interface
  rhi/null/    a backend that does no GPU work, for tests
  backends/    picks the backend (LENS_BACKEND=vulkan|null)
  engine/      application, scene (ECS), assets, glTF import, scripts, scene files, renderer;
               talks to graphics only through rhi
apps/sandbox/   the windowed application        apps/headless/  renders to a PNG without a window
apps/inspect/   lists the contents of a scene or model, no GPU needed
resources/     shaders and sample models
tests/         unit tests that run against the null backend
```

Making things move (scenes, scripts): see `docs/scripting.md`. The math types and the coordinate conventions:
see `docs/conventions.md`.

Decisions taken while building the proof of concept are collected in `docs/poc-decisions.md`.
