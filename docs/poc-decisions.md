# Proof-of-concept decision log

Decisions made autonomously while building the proof of concept, so they can be discussed afterwards.
Each entry says what was decided, why, and what the alternative was.

## Backend hardening

- **Vsync is on again.** The present mode prefers `MAILBOX` and falls back to `FIFO`. (The earlier uncapped
  mode was only for reading the frame rate.) A `LENS_VSYNC` setting can come with the engine configuration.
- **`LENS_VK_CHECK` for every `VkResult`.** It throws with the call text, the result name and the source
  location (`std::source_location`). Alternative: return codes everywhere; rejected as too noisy for a PoC.
- **`Immovable` base class** instead of writing move constructors: Vulkan owners are never copied or moved,
  they live in `unique_ptr`s or as plain members. Alternative: movable RAII wrappers (more code, no need yet).
- **Dependencies are passed as references to the owning object** (`const Device&`), not as pointers to
  handles. Handles are copied by value where needed (they are small and stable).
- **VMA 3.3.0 through FetchContent** for buffer memory. `Allocator.hpp` and `Buffer.hpp` forward-declare VMA's
  opaque handles so the large VMA header stays out of every translation unit.
- **Stable objects are plain members of `Core`; objects that depend on the window size are `unique_ptr`s**
  that are rebuilt on resize. Declaration order is the dependency order.
- **Command buffers: one per frame in flight (2)**, not one per swapchain image (3).
- **Queue families are computed once** in `Device` and read from there. `findQueueFamilies` prefers one
  family that can both draw and present.
- **`Device::immediateSubmit`** (fence-based, own transient pool) replaces creating a pool and calling
  `vkQueueWaitIdle` for each copy.
- **Alpha blending was switched off** in the pipeline: the geometry is opaque and the result is identical.
- **Known limitation:** the render pass is built once. If a resize ever changed the swapchain *format*
  (for example moving to an HDR display) it would be stale. Dynamic rendering, used later, removes the problem.

## Testing approach

- **Screenshots without screen-recording permission:** `scripts/capture.sh` uses the Vulkan SDK screenshot
  layer, so frames are read from the GPU.
- **`scripts/selftest.sh`** runs the app with two env-var test hooks (`LENS_RESIZE_AT_FRAME`,
  `LENS_EXIT_AFTER_FRAMES`) in `Core::start`. It checks the exit code, that the swapchain was recreated, and that the
  validation layer printed nothing. The hooks are tiny but they are test scaffolding inside production code;
  they should move into the application layer once there is one.

## Project structure

- **One include root, `include/`, with `#include <lens/<module>/X.hpp>`.** Implementation lives in
  `src/<module>/`. Alternative: headers next to sources; rejected because a public include root makes the
  module boundaries visible.
- **Three static libraries so far, with dependencies pointing downwards only:**
  `lens_engine` -> `lens_rhi_vulkan` -> `lens_platform`. The libraries have aliases (`Lens::engine`, ...).
  `lens_rhi` (the API-neutral interface) does not exist yet: an empty library would only be a placeholder.
  It appears when the interface is extracted.
- **Namespaces follow the modules:** `Lens::Platform`, `Lens::Rhi::Vulkan`, `Lens::Engine`. Capital letters, as
  requested. `Immovable` stays in `Lens` (`lens/common/`).
- **The Vulkan backend currently depends on `lens_platform`** (it needs the GLFW window to create a surface and read
  the framebuffer size). That edge must disappear when the interface is extracted: the platform layer will hand the
  backend a small "native window" description instead.
- **`Core` became `Renderer` and `Engine` became `Application`.** `Renderer` is still a prototype that owns the Vulkan
  objects directly; it is replaced by an interface-based renderer later.
- **`Constants.hpp` (validation on/off) moved into the Vulkan backend**; it is a Vulkan concern.
- **The application lives in `apps/sandbox/`.** Other applications (a headless one) get their own folder.
- **Warnings are applied per target** through `cmake/Warnings.cmake`; GLFW, GLM and VMA are `SYSTEM` includes.
- **Shaders are compiled by the top-level CMake file** into `build/shaders` and found through the compile definition
  `LENS_SHADER_DIR` (a deliberate stop-gap until the engine has an asset system).
