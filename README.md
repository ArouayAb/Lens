# Lens

A small Vulkan rendering engine, built as a learning project.

## Build and run

Requirements: CMake 3.25+, Ninja, the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home), a C++20 compiler and
[mise](https://mise.jdx.dev). GLFW, GLM and the Vulkan Memory Allocator are downloaded by CMake.

```
mise run run        # build and start the demo (or: ./build/lens resources/models/sample.gltf)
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
  common/      shared plain types: vertices, meshes, image data
  platform/    window, input and clock (GLFW), knows nothing about graphics APIs
  rhi/         the API-neutral rendering interface (buffers, pipelines, command lists, render targets)
  rhi/vulkan/  Vulkan implementation of the interface
  rhi/null/    a backend that does no GPU work, for tests
  backends/    picks the backend (LENS_BACKEND=vulkan|null)
  engine/      application, scene (ECS), assets, glTF import, renderer; talks to graphics only through rhi
apps/sandbox/   the windowed application        apps/headless/  renders to a PNG without a window
resources/     shaders and sample models
tests/         unit tests that run against the null backend
```

Decisions taken while building the proof of concept are collected in `docs/poc-decisions.md`.
