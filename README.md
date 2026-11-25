# Lens

A small Vulkan rendering engine, built as a learning project.

## Build and run

Requirements: CMake 3.25+, Ninja, the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home), a C++20 compiler and
[mise](https://mise.jdx.dev). GLFW, GLM and the Vulkan Memory Allocator are downloaded by CMake.

```
mise run run        # build and start
mise run selftest   # resize and close the app by itself, fail on any validation message
mise run capture    # run for a few seconds and save one frame to captures/frame.png
mise run release    # optimized build in build-release/
mise run clean
```

## Layout

```
include/lens/<module>/   public headers      src/<module>/   implementation
  platform/    window (GLFW), knows nothing about graphics APIs
  rhi/vulkan/  the Vulkan implementation of the rendering layer
  engine/      application and renderer
apps/sandbox/  the executable
```

Decisions taken while building the proof of concept are collected in `docs/poc-decisions.md`.
