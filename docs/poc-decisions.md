# Decision log

Decisions made while building Lens, so they can be discussed afterwards. Each entry says what was decided, why, and what the alternative was.

**This is a history.** Entries are kept as they were written, with the state of the code at the time; they are not edited when the code changes. Where a later
decision replaced an earlier one, the table below says so, and the last section ("Audit and refactoring", 2026-11-26) gives the reasons. For how things are *now*,
read the code and the other documents in this folder (`conventions.md`, `entities.md`, `assets.md`, `threading.md`, `logging.md`, `testing.md`, `roadmap.md`).

## Superseded since (read this before the entries)

| An entry below says | What is true now |
|---|---|
| `scripts/` with `capture.sh`, `selftest.sh`, `coverage.sh`, `compare_ppm.py` | Gone. The folder is `tools/` and holds three generators for sample files. Tests are C++ (`tests/e2e`). |
| Every function of `internal/` logs its start and end (`LENS_LOG_BEGIN`, `LENS_RETURN`, `instrument_logging.py`) | Gone. `LENS_LOG(level, "text {}", values)` at a few boundaries; the tool, its libclang dependency and `.venv` were deleted. |
| Presets `window`, `coverage`, `ci`; `-DLENS_E2E_WINDOWS=ON`; the `coverage` target; a long list of `mise run` tasks | Presets are `debug`, `release` and `sanitize` (with workflows). The window tests are always built and run with `ctest --preset window`. Coverage was dropped. mise has 6 tasks. |
| Sanitizer builds and fuzzing are "not set up" | The `sanitize` preset (ASan and UBSan) runs all tests, and `LoaderRobustness.test.cpp` damages every loader's input. |
| Handles are indices; assets live as long as the engine; a duplicate name replaces the first | Handles carry a generation, assets are released (`Assets::release`), loads are shared, and a duplicate name is an error. See `assets.md`. |
| `Scene` has `setMesh`, `setCamera`, `setLight`... as virtual functions | Parts are read and written by type (`component<T>`, `set`, `has`, `remove`) over `ComponentKind`; the named functions are inline wrappers. |
| `Renderer` draws everything and has a setter for each setting (`setExposure`, `setSamples`, `setShadowQuality`...) | One `RenderSettings` struct, `ShadowPass` and `ScenePass`; `Renderer::setSettings` is the one call. |
| `GlfwWindow::setMode` holds the mode logic | The logic is `WindowModes`, tested with a recording window system. `GlfwWindow` only makes the GLFW calls. |
| A tile lists up to 32 lights by number and keeps the 32 nearest to the camera ("Tiles, not clusters", phase 13) | A tile has a **mask** of 128 bits, one for each light, and no light is ever left out (#16, lights that appear and disappear: the cap cut the farthest lights of a busy tile, a different one as the camera moved). The setting `lightCulling` is as before. |
| The library prints "Swapchain recreated" to standard output | It is a log line. A few messages the player must see (a missing Vulkan driver, a damaged settings file) still go to standard error. |
| The version is written in several places | In `include/lens/Api.hpp` only; CMake and `Lens::version()` follow it. |
| A model is placed as one entity per part, flat, and Collector keeps its parts in place with an `Attached` entity ("there is no parent and child yet") | There is a hierarchy (12.1): a model is a root entity with its nodes below it, and `Attached` is gone. |
| The engine has no text for games; Collector's HUD is the window title | There is a canvas (12.2): text and rectangles, Collector draws a HUD with it, and the title keeps the project's name. |
| Input is the keyboard and the mouse, and "gamepads will come later"; Collector reads W A S D and R directly | Gamepads, actions with rebindable bindings and the input settings exist (12.3); Collector reads actions. |
| "Audio: miniaudio, `loadSound`, `play`"; "the audio section of the settings arrives with 12.6" | Done in 12.6: see `audio.md` (what is built) and the entry "12.6 Audio" below (why). |
| Collector's collisions are circles on the ground (`Collision.hpp`) and its arena is a clamp | Colliders and `Physics` (12.4 and 12.5): walls are boxes the player's sphere slides along, pickups and hits are overlap tests. |
| The fixed step is `ClockConfig::fixedStep`; nothing is simulated ("rigid bodies come later") | The rate is a setting (`physics.stepsPerSecond`, `physics.timeScale`), and rigid bodies are simulated with Jolt (12.7). |
| Windows and Linux "have not run any of this" | Still true. Windows is a tracked, low-priority goal (see the roadmap); nothing was run on Linux. |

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

## 3D basics

- **Dynamic rendering replaced render passes and framebuffers** (`RenderPass`, `Framebuffers` are gone). It is core in
  Vulkan 1.3, supported by MoltenVK, and removes two classes. It also makes the later API-neutral layer simpler,
  because Metal, D3D12 and WebGPU all say "begin rendering to these attachments". The device now *requires*
  `dynamicRendering` and `synchronization2` and refuses GPUs without them.
- **Explicit image barriers (`synchronization2`)** transition the swapchain and depth images every frame. Verbose but
  it is the real Vulkan model, and there are no hidden layout changes any more.
- **Depth: one `D32_SFLOAT` image per frame in flight** (2), recreated on resize. One image per swapchain image
  would also work; per frame in flight is enough because frames are fenced.
- **Two descriptor sets:** set 0 per frame (camera, light uniform buffer, one per frame in flight), set 1 per
  material (texture). The model matrix is a push constant. This split is what a multi-object, multi-texture scene
  needs, so it should not need redesigning when the engine layer loads real assets.
- **One vertex format for every mesh** (`Lens::Vertex`: position, normal, uv) in `lens/common`, plus `MeshData`.
  Alternative: flexible vertex layouts; unnecessary for now.
- **Camera lives in the engine layer and is pure math.** The projection flips Y (Vulkan's clip space Y points down)
  and the aspect ratio comes from the swapchain extent every frame; `GLM_FORCE_DEPTH_ZERO_TO_ONE` is set on the
  common library so every user of GLM agrees on Vulkan's 0..1 depth. Front faces are counter-clockwise because of
  the flip.
- **Lighting is intentionally minimal:** one directional light, ambient 25%. Real materials come with the engine layer.
- **Textures are RGBA8, sRGB, no mipmaps, no anisotropy yet.** Mipmaps and anisotropic filtering are quality features
  that need a blit chain and an optional device feature; left out of the PoC.
- **Test hook `LENS_FIXED_TIME`** freezes the animation so captured frames are reproducible.
- **The shader is not shared with the pipeline via reflection;** the C++ structs (`FrameUniforms`,
  `MeshPushConstants`) and the GLSL blocks are kept in sync by hand and by comments.

## Rendering interface (rhi) and backends

- **The interface is abstract C++ classes owned through `unique_ptr`** (`Rhi::Device`, `Buffer`, `Texture`, `Pipeline`,
  `BindGroup`, `CommandList`, `RenderTarget`). Alternative: opaque integer handles with a resource table, which is
  faster and safer against stale handles, but more machinery. The virtual call cost is irrelevant at this scale.
- **The vocabulary is the common subset of Vulkan, Metal, D3D12 and WebGPU:** buffers, textures, pipelines, *bind groups*
  (WebGPU's name for descriptor sets), command lists, "begin rendering to these attachments". Render passes,
  framebuffers, semaphores, fences, image layouts, memory types and descriptor pools are **not** visible; the
  backend hides them. This is what keeps Metal, D3D12 and a WebGPU backend possible without redesign.
- **A render target owns its frame machinery.** The engine sees `beginFrame()` (may return null: minimized or
  resizing), a command list, `endFrame()`, and `framesInFlight()` / `frameIndex()` so it can keep one uniform buffer
  per frame in flight. Window resizing is detected inside the target by comparing the window's framebuffer size
  with the size at the last rebuild, so it needs no flag from the platform layer.
- **Shaders are referred to by logical name** (`"mesh"`); the Vulkan backend appends `.vert.spv` / `.frag.spv`.
  The shader language and the cross-compilation strategy (Slang, HLSL + SPIRV-Cross, ...) are still undecided, as
  agreed; this is the one place that has to change when it is.
- **One fixed vertex format (`Lens::Vertex`)** instead of describing vertex layouts in the interface.
- **The device is created with an optional window** because Vulkan picks the GPU by what can present to the window.
  A Vulkan device supports one window (its target must use the window it was created with). Headless devices pass no
  window and need no swapchain extension.
- **Backends are selected in `lens_backends` only** (`LENS_BACKEND=vulkan|null`). `lens_engine` links just the
  interface, so it cannot include a Vulkan header; its static library references no Vulkan symbols.
- **The Vulkan backend still links GLFW** (privately) to create a surface from the window pointer. A Metal or D3D12
  backend would take the native window handle instead; `Rhi::NativeWindow::handle` is deliberately a `void*`.
- **The null backend validates usage** (drawing outside a render pass, mismatched bind group entries, writing to
  GPU-only buffers all throw) and counts calls. It doubles as a test double and as proof the engine is API-free.
- **Tests use doctest v2.4.12** (v2.4.11 declares a CMake minimum that CMake 4 rejects), registered with CTest.
- **Known limitations:** resources must be destroyed before their device; pipelines are built for the target's
  colour format at creation and are not rebuilt if it changes; `dynamic_cast` checks every resource passed back to the
  Vulkan backend (cheap, and it turns a wrong-backend bug into an exception).
- **Offscreen targets are in the interface and implemented by the null backend only.** The Vulkan implementation is next.

## Platform, input and headless rendering

- **The window no longer owns the loop.** `Window` offers `pollEvents()`, `shouldClose()`, `requestClose()`; the engine's
  `Application` runs the loop. A headless program simply never creates a window. (Before, `Window::startLoop` was a
  template that called back into the renderer.)
- **`Input` is plain state, fed by events.** Keys and buttons have `isDown` / `wasPressed` / `wasReleased`, the mouse has
  position, per-frame delta and scroll. `Window` translates GLFW callbacks into those events, and the events are public so
  tests (and future input sources, e.g. a replay file) can feed it. Only a small, fixed set of keys exists for now.
  OS key repeat is deliberately not a new press.
- **`Clock`** gives delta time and elapsed time; `Application` passes elapsed time to the renderer with `setTime`.
  Headless tools set the time explicitly, which makes renders reproducible.
- **Frame-rate display moved to `Application`** (it only sets the title once per second).
- **The Vulkan offscreen target renders to an `R8G8B8A8_SRGB` image.** sRGB so the bytes equal what a window shows and
  what a PNG expects. A render of the same scene in a window and offscreen is **pixel-identical** (checked on 5.5 million
  pixels with `scripts/compare_ppm.py`).
- **`readback()` waits for the whole GPU** (`vkDeviceWaitIdle`) and copies through a host-readable buffer. Simple and
  correct; pipelined readback would be a later optimization.
- **Headless devices have no surface:** the Vulkan instance skips the windowing extensions and the device skips the
  swapchain extension. The validation layer caught a real ordering mistake while building `lens_headless` (resources were
  destroyed before the GPU finished), which is now fixed.
- **stb (image loading/writing) is pinned to a commit** because it has no releases. `lens_common` exposes `loadImage`,
  `savePng` and `saveImage` (PNG, or raw PPM by extension for exact comparisons).
- **`lens_headless`** renders the scene to a PNG/PPM: `--output --width --height --time --backend`.
- **GPU tests skip themselves** when no Vulkan device exists, so the suite still passes on machines or CI without a GPU.
- **Not done:** gamepads, text input, key rebinding, high-DPI scale reporting.

## Engine layer: scene, assets, glTF

- **ECS on EnTT v3.16.0** (v4.0.0 exists but is brand new). `Scene` wraps the registry and exposes it with
  `registry()` so systems can loop over components directly. Entities are plain ids; `NullEntity` is the "none" value.
  Alternative: a hand-written ECS; EnTT is mature and header-only, and the wrapper keeps the rest of the engine
  from depending on its details.
- **Components are plain structs:** `Name`, `Transform` (position, quaternion rotation, scale), `MeshRenderer`,
  `CameraComponent`, `DirectionalLight`. There is **no parent/child hierarchy yet**: transforms are world transforms,
  and imported nodes are flattened with their world matrices baked in.
- **Assets are owned by `Assets` and referred to by small handles** (`MeshHandle`, `MaterialHandle`). Handles survive
  storage growth and are safe to store in components. Nothing is ever unloaded until `Assets` is destroyed.
- **A material is just a base colour texture** (plus its bind group) for now. glTF base colour *factors* become a
  1x1 texture; if a material has both a texture and a factor, the factor is ignored. Metallic/roughness, normal maps
  and emissive are not used by the shader yet.
- **glTF import with cgltf v1.15** (single header, not added through its own CMake file, which needs an old CMake).
  Supported: triangle meshes with positions, normals, one UV set; external or `.glb`-embedded base colour images;
  node world transforms; meshes and materials shared by several nodes are uploaded once. Not supported: skins,
  animation, cameras/lights in the file, KHR extensions, sparse accessors, images as `data:` URIs (a clear error says
  so). Missing normals are generated (smooth).
- **A real sample model is committed** (`resources/models/`, produced by `scripts/make_sample_model.py`) so the importer
  is tested against an actual file with an external texture, a material factor and node transforms.
- **The renderer draws whatever the scene contains:** every `Transform` + `MeshRenderer`, the active camera (a default
  viewpoint if there is none) and the first `DirectionalLight`. It rebinds the material only when it changes. No
  sorting, no culling, no instancing yet.
- **`Application` owns the scene and assets and exposes `onUpdate`.** The callback gets delta time, absolute time, the
  scene, the assets and the input. It runs before drawing each frame. This is the hook scripting builds on.
- **The demo scene is built from entities** and its animation is a pure function of time, so it renders the same
  picture as the earlier hard-coded scene (73 of 1.85 million channel values differ, by at most 3: float rounding).
- **`LENS_FIXED_TIME` moved to the application's update time** (it used to live in the renderer).
- **Not done yet:** scene file format, entity hierarchy, frustum culling, multiple lights, shadows, text.

## Scripting and tooling

- **Scripts are native C++ classes** (`Script::onStart`, `onUpdate`) attached to entities by name, not an embedded
  language. They are fast, typed and need no extra runtime. The cost: changing one means recompiling, which plugins
  soften. Alternative for later: Lua or another language behind the same `Script` interface (a `LuaScript` that
  forwards to a file); nothing in the engine would change.
- **Scripts are created from names plus parameters** (`ScriptRegistry`, `ScriptParams`) so scene files and plugins can
  use them. `ScriptParams` is a small map of numbers, vectors and strings; the engine API does not expose the JSON library.
- **The `Scripts` component is move-only** (it owns the script objects). Scripts may create entities, attach scripts and
  destroy entities while running; removing an entity (including itself) goes through `Scene::queueDestroy`, applied after
  all scripts ran, because deleting a script while its own function executes would be undefined behaviour.
- **The built-in `Spin` and `Orbit` are pure functions of time** (not accumulated with delta time), so the demo is
  reproducible in tests and headless renders. `FlyCamera` is input-driven and accumulates, as a camera should.
- **Scenes are JSON** (nlohmann/json v3.11.3, comments allowed), loaded by `loadScene`. Error messages always include the file
  name. Meshes and materials are looked up by name; the engine provides `cube`, `white`, `checker`. The hard-coded C++
  demo scene was deleted: the demo is now `resources/scenes/demo.json`, and its render matches the old one (max
  difference 7 of 255 on a few pixels, from rounded numbers in the file).
- **Plugins are shared libraries** loaded with `dlopen` (macOS and Linux; a Windows `LoadLibrary` branch is the obvious
  next step). They export `lens_create_plugin` / `lens_destroy_plugin` through the `LENS_PLUGIN` macro, so the plugin's own
  code allocates and frees its object. C++ objects cross the boundary, so a plugin must be built with the same compiler
  and engine version; the example is built in the same CMake project, which guarantees that. A stable C ABI would remove
  this limit at the price of a much larger API surface; not worth it for a PoC.
- **Unload order is a real trap and a test caught it:** the script registry holds factory functions whose code lives in
  the plugin, so it must be destroyed *before* the library is unloaded. `Application` declares the plugin manager first
  (so it is destroyed last) and the tests and the headless tool do the same; `Plugin.hpp` documents the rule.
- **Tools built on the engine:** `lens_inspect` lists a scene file or glTF model using the null backend, so it needs no GPU
  or window; `lens_headless` renders to an image. Both are examples of how a tool uses the same libraries as the game.
  No in-window UI (no ImGui) yet: it would need a backend-specific renderer and is a big step by itself.
- **Not done:** hot reloading of scripts and scenes, a scene *writer* (saving what was edited), an editor, Windows plugins,
  script-to-script communication beyond reading the scene, physics, audio, animation.


## Own math types, plugins removed (design correction)

The first poc used GLM and exposed GLM, EnTT and GLFW types in public headers. The goal turned out to be a *library with
a code-only API*, so:

- **`lens/common` became `lens/core`** and gained our own math: `Vec2/3/4` (+ integer versions), `Angle`, `Size`, `Rect`,
  `Color`, `Quat`, `Mat4`. `Point` is an alias of `Vec2`; `Size` is separate on purpose. Header-only, `constexpr`
  operators, `Rect` half-open. See `docs/conventions.md`.
- **GLM is gone from the engine** and only remains in `tests/math_tests.cpp` as a reference implementation: 29 test cases
  (1383 assertions) check our matrices, projections, quaternions, Euler angles and slerp against it. Rendering the same
  scene with our math gives the same pixels as with GLM (the same 1084 slightly different values against the very first
  reference image, all from rounded numbers in the scene file).
- **`Angle` replaces bare degrees/radians floats** in the public types (`CameraComponent::fovY`, scripts, scene loading).
- **Image file reading moved from `common` to `platform`**, so `core` has no stb dependency.
- **The plugin system was removed.** C++ objects across a shared-library boundary need identical compilers and engine
  versions, which does not suit a library that is shipped as a binary. If dynamic extension is wanted later it should go
  through a small stable C interface.
- **A header bug the tests did not catch at first:** `Angle.hpp` forgot `<compare>` and only compiled because the test
  framework included it first. Every core header is now also compiled on its own.


## One shared library with a strict public API (phase 9b)

The goal was refined again: users should drop **one library file** next to their game, plus headers, and write `main`.

- **Public headers moved to a small, stable surface.** `include/lens/` now holds only abstract interfaces (`Engine`, `Scene`,
  `Assets`, `Window`, `Input`, `Script`, `ScriptParams`), plain types (`Transform`, handles, math) and inline helpers.
  Everything else moved to `internal/` and is private: EnTT, GLFW, Vulkan, the renderer, the rhi and the backends.
- **ABI rules** (the library is a binary built with another compiler than the user's): pure virtual interfaces with
  protected destructors; objects created and released by the library (`Ptr<T>` calls `release()`); no `std::` types or
  exceptions in virtual signatures; errors as return values plus `lastError()`; the user's `Script` objects are allocated and
  freed on the user's side.
- **One entry point.** `Engine::create()` builds the window (or none), the device, assets, scene, scripts and renderer;
  `engine->run()` runs the loop, or `beginFrame()`/`endFrame()` for control. `renderToImage` gives offscreen rendering.
  Application-level environment variables (`LENS_BACKEND`, fixed time, resize/exit frames used by the self test) moved out of the
  library into the `demo` example: a library should not read the environment on its own.
- **Build:** the sources are compiled once as an object library and linked twice: the shared library `lens` (symbols hidden,
  exports limited to `Lens::createEngine/version/lastError`, third-party code statically linked and its symbols not exported)
  and a static `lens_internal` used only by the white-box tests.
- **Tests:** `api_tests` use only public headers and the shared library, as a user would; `internal_tests` reach private
  classes (exact-time scripts, renderer calls on the null backend); a build-time check compiles each public header alone
  against `include/` only, so a third-party include in a public header breaks the build.
- **Verified:** warning-free Debug and Release builds, all tests pass, the self test passes without validation messages, a
  program built outside the project with only the headers and `liblens` runs, a CMake consumer through `find_package(Lens)` builds,
  Debug and Release pictures are identical, and the window picture equals the offscreen picture (0 of 3,686,400 pixels differ).
- **Known limit (next, 9c):** `libvulkan` is still linked at build time, so "drop in" still needs the Vulkan loader on the user's
  machine. Loading it at run time (volk) removes that, and also lets `Backend::Auto` fall back to the null backend cleanly.

- **`src/` was renamed `internal/`** (headers and sources side by side) so the public/private split is visible in the name: only `include/` ships.


## Shippable: shaders inside the library, CI (phase 10)

- **The shaders are embedded in the library.** Before, the compiled shaders lived in `build/shaders/` and the library found
  them through a compile-time absolute path (`LENS_SHADER_DIR`), so it only worked on the machine that built it.
  Now `cmake/EmbedShaders.cmake` turns each compiled `.spv` into a byte array in a generated source file
  (`build/generated/EmbeddedShaderData.cpp`) that is linked into the library, and `embeddedSpirv("mesh.vert")` copies
  it into an aligned `uint32_t` vector for Vulkan. The shader compiler (`glslc`) is needed to *build* Lens, never to
  *run* it. The file-reading code (`Spirv.cpp`) is gone.
- **Checked:** with `build/shaders/` moved away, rendering gives the identical picture and all tests pass, and the
  library file contains no build path. Unit tests check that the embedded shaders are valid SPIR-V (magic number) and that an
  unknown name lists the known ones.
- **Rejected:** a runtime environment variable to load shaders from disk during development. A library should not read
  the environment; a rebuild is quick enough.
- **Install:** the installed library has an rpath of its own folder (`@loader_path` / `$ORIGIN`), so dependencies shipped
  next to it are found first.
- **CI** (`.github/workflows/ci.yml`): Linux (ubuntu 24.04, software Vulkan through lavapipe), macOS 14 and Windows 2022,
  Release builds, tests, and an install. Linux and macOS build with `LENS_WARNINGS_AS_ERRORS=ON`. **Not verified:** nobody
  has built Lens on Linux or Windows yet, so Windows is marked experimental (allowed to fail) and the Linux package list
  is a best guess until the first run.


## Texture quality: mipmaps, anisotropy, samplers (step 11.1)

- **Every texture gets a full mip chain by default.** `TextureDesc` has `mipLevels` (0 = full chain, 1 = none) and a `SamplerDesc`
  (filter, mip filter, wrap U/V, anisotropy). The Vulkan backend generates the levels on the GPU with a chain of linear
  `vkCmdBlitImage` calls: each level is the source of the next, and every level ends readable by shaders. Formats the GPU cannot
  blit with a linear filter keep one level. `ImageBarrier` can now name a range of mip levels.
- **Anisotropic filtering** is enabled on the device when the GPU has it, and the sampler asks for `min(requested, limit)`.
  It is skipped with a nearest filter. The default request is 16, which the GPU then clamps; the settings system (step 11.2)
  will make it a user setting.
- **Public API:** `TextureOptions` (mipmaps, filter, wrapU/V, anisotropy) in `Assets.hpp`. The virtual functions now take the options;
  inline overloads keep the old call forms working. Adding virtual functions changes the interface layout, so programs must be
  rebuilt against the new headers (fine before 1.0, noted for the version policy).
- **glTF samplers are honoured** for the base colour texture: nearest/linear mag filter, "no mip levels" for min filters 9728 and
  9729, clamp, mirror and repeat wrap. The sample model now has a deliberately unusual sampler (nearest, clamp, mirror), generated by
  `scripts/make_sample_model.py`, so the mapping is tested with a real file.
- **Checked:** a floor with a very fine checker seen from just above: the neighbour-pixel difference far away drops from about 88
  without mipmaps to 0 with them, and anisotropy changes the picture on this GPU. Null-backend tests check the mip-level maths
  (including odd sizes), the validation of descriptions and the counting of mip levels; options-to-description mapping is unit tested.
- **Not done here:** a global anisotropy cap as a user setting (11.2), mipmaps for data textures or HDR formats, compressed textures.
- **The examples use the new options.** Scene files accept `"mipmaps"`, `"filter"`, `"wrap"` (one name or `[u, v]`) and `"anisotropy"` on a
  material, with errors that name the file and the problem. A new example, `lens_textures` (keys 1 and 2), shows mipmaps and anisotropy on a very
  fine checker floor and a nearest versus a linear filter on the same pixel-art heart; `--headless --screenshot` renders it for documentation
  and checks. Collector loads `assets/floor.jpg` (a CC0 paving-stone texture from ambientCG, see `games/collector/assets/LICENSE.md`) through `loadMaterial` and draws the floor as a quad whose picture repeats every 6 units
  (one floor mesh per arena size, reused between rounds); without an asset folder it generates a plain grid. The other sample pictures are generated by
  `scripts/make_textures.py`, so they can be regenerated and are deterministic.


## Engine settings, statistics and the developer overlay (step 11.2)

- **Engine side or game side:** the engine provides the mechanism, the game the policy. The engine has `EngineSettings`, applies a
  change (swapchain rebuild for vsync, window mode, sampler rebuild for the anisotropy ceiling), limits it to the machine's
  `Capabilities`, saves and loads the JSON file, and collects the statistics. The game decides which keys or menu items change what, when to apply,
  where the file lives and how to show the numbers. The one exception is the overlay key (F3 by default): the engine reads
  that single key for the overlay, and a game that wants the key sets it to `Key::Count`. `lens_textures` plays the game: keys 1 to 5,
  F3, F5, F9 and Tab are all its own code.
- **Settings** are plain data in `include/lens/app/Settings.hpp`. `EngineConfig` is only what creating the engine needs and carries an initial
  `EngineSettings` (the old `EngineConfig::windowSize` moved to `settings.graphics.windowSize`). `applySettings` never fails for a value the
  machine cannot do: it limits it and says `adjusted`; `engine->settings()` shows what is in force. Vsync is a mode (off, on, low latency);
  `Capabilities` lists the modes the machine offers (macOS offers off and on, no mailbox mode) and `nextVsyncMode` cycles through them.
- **The anisotropy setting is a ceiling.** A texture's level is the lowest of its own request, the GPU's limit and the ceiling. Changing it waits
  for the GPU, rebuilds the samplers of all textures and rewrites the descriptors that point to them: the device keeps a registry of its textures and
  bind groups for this. The registry stores raw pointers, so a bind group must not outlive its textures (already the Vulkan rule).
- **Window modes** (windowed, borderless, fullscreen) are on the public `Window` interface (`setMode`) and implemented with GLFW monitor calls; leaving
  windowed remembers position and size. Not verifiable without a display: the self test exercises the calls and the swapchain rebuilds, but a human has to
  look at the result.
- **Settings file:** JSON with a `"version"`, every key optional, unknown keys ignored, wrong types ignored (the value keeps what it had), comments allowed,
  keys written as names (`"F3"`, `"none"`). `loadSettings` does not clamp; the values go through `applySettings` like any others.
- **Statistics:** `StatsCollector` is pure arithmetic (ring buffer of 120 frame times, average, minimum, maximum, the 99th percentile as "1% low"), fed by the engine's
  measurements. Frame time is the time between two frames; the CPU stages are events, scripts, acquire (waiting for the GPU and a free image), record, and present
  (where vsync waits). Draw calls and triangles come from the renderer. Asset memory (meshes, textures with their mip levels) is known exactly and is current every
  frame; GPU memory (from the allocator's heap budgets, device-local heaps only), process memory and CPU load (per OS: `task_info` or `/proc`, `getrusage` or
  `GetProcessTimes`) are asked about once a second. With `collectStats` off only the frame count is kept.
- **The overlay is part of the engine and optional** (`developer.overlay`, toggled by `overlayKey`). It needed a 2D pipeline, so the first part of the pipeline
  generalisation came forward from 11.5: `PipelineDesc` now has a `vertexLayout` (an empty one means the mesh layout, so nothing else changed) and `blend`
  (none or alpha); the null backend validates layouts. The first version used a 5x7 bitmap font drawn by hand; see "Smaller overlay, finer font" below for what replaced it. The overlay's content and layout (`OverlayBuilder`, `buildOverlay`) are pure and tested; `OverlayRenderer` draws
  them with its own pipeline at the end of the scene pass, so the overlay also appears in `renderToImage` and screenshots. The text size is a whole number of
  screen pixels per font pixel and grows with the picture (picture height / 360).
- **Exports check:** a CTest (`lens_exports`) lists the library's exported symbols and fails if there is anything but `createEngine`, `version`,
  `lastError`, `loadSettings` and `saveSettings`. Verified to fail on a library that exports everything. The Windows branch (`dumpbin`) is untested.
- **Checked:** unit tests for clamping, file round trips and error cases, frame-time statistics, process info, the overlay's content and layout, rendering counters,
  the null backend's validation; public API tests for settings, capabilities, stats and the overlay key; a test on a real GPU that the overlay changes the panel
  area and nothing else. A scripted run of the example with the validation layer on (vsync cycle, ceiling changes, window modes, overlay, save and load) gave
  no validation messages.
- **Not done here:** GPU time per pass (11.5), input and audio sections of the settings (12.3, 12.6), an on-screen log, text for games (12.2).

### Smaller overlay, finer font (follow-up to 11.2)

- **The hand-drawn 5x7 font was replaced by Roboto Mono**, an anti-aliased monospace font (SIL Open Font License 1.1, unmodified, licence kept in
  `resources/fonts/OFL.txt` and installed to `share/lens/licenses`). The 125 KB TTF is embedded in the library by `cmake/EmbedBinary.cmake`, like the shaders, so
  there is still nothing to find on disk. The old font was chunky because every font pixel was drawn as several screen pixels; the new one is baked at the real size.
- **Baking:** `OverlayFont` runs stb_truetype (already a dependency, pinned with the other stb headers) over ASCII 32 to 126 at one pixel height and builds a square
  RGBA atlas (white, with the letter shapes in alpha) plus a 4x4 solid block for rectangles. Letters are drawn one atlas pixel to one screen pixel at whole-pixel
  positions with a nearest filter, so they stay exactly as baked. Each letter is rounded on its own, so the spacing stays even with a fractional advance.
- **Size:** `overlayFontHeight` is picture height / 60, at least 9 pixels: 12 px at 720 lines, 24 px at 1440 (a Retina window), so the panel has the same physical size on
  every screen. It is about a quarter of the area of the first version. The overlay renderer bakes again, after waiting for the GPU, only when that size changes
  (a large resize).
- **Lowercase now works** (the text is no longer capitals only). The same baking code is what the text canvas for games (12.2) will use.
- **Tests:** the font is checked for size scaling, monospace advance, full ASCII coverage, anti-aliased edge pixels, the solid block and the layout (whole-pixel positions,
  one advance apart, everything inside the panel, a bar's height); null-backend tests still count one extra draw and one extra pipeline for the overlay.

- **Where the settings file lives is the game's decision, and the textures example first got it wrong:** its default was a path relative to the current directory,
  so running it from the repository root and pressing F5 left a `lens_textures_settings.json` there. The example now keeps it in the user's settings folder
  (`~/Library/Application Support/Lens`, `$XDG_CONFIG_HOME/lens` or `~/.config/lens`, `%APPDATA%/Lens`), creating the folder, and `--settings FILE` overrides it.
  `*_settings.json` is in `.gitignore` as a safety net. A shared helper for "the folder where a game keeps its data" may belong in the public API later;
  for now it is the game's code.
- **Collector got the settings shortcuts too** (3 vsync, 4 window mode, 5 anisotropy ceiling, F5 save, F9 load; F3 is the engine's), as game-side code in
  `SettingsKeys`, because only the textures example had them and the engine deliberately has none. The game loads its saved settings at start (not when
  headless), prints what a key did, and has a `--selftest` that presses the keys by itself. The settings-folder helper now exists twice (example and game), which is
  the argument for a public helper if a third place needs it. Limit of the checks: keys are fed through the engine's input in tests and the self test; a physical
  keyboard goes through GLFW's callbacks, which the keys WASD already use, but could not be exercised here (macOS blocks automated keystrokes).

### Consistent overlay resolution, no blurry fullscreen (follow-up)

- **Symptom:** the overlay was a different size in every window mode and looked blurry in fullscreen. Measured on a 3024x1964 Retina panel: windowed 2560x1440
  (font 24 px), borderless 3024x1964 (font 33 px), exclusive fullscreen 1920x1200 (font 20 px).
- **Two causes.** (1) The font height came from the picture height (height / 60), so it changed with every mode and every resize, and each change re-baked the font
  after a GPU wait. (2) On macOS GLFW's exclusive fullscreen switches the display to a lower, non-Retina mode (1920x1200 here) and the system stretches it to the
  panel. The frame the GPU produced was crisp; the blur happens after, and it blurs the whole picture, not only the overlay.
- **Fix 1: the text size comes from the screen's pixel density.** `Window::contentScale()` (public; framebuffer width / window width: 1 on an ordinary screen,
  2 on Retina) times 12 gives the font height, times a new `developer.overlayScale` setting (default 1, limited to 0.5 to 4, key 6 in the testbed and in Collector).
  The size of the window or picture is not an input any more, so the overlay is the same size in every mode and does not re-bake when the window is resized;
  it re-bakes only when the window moves to a screen with another density or the scale changes. A picture without a window (renderToImage in a headless engine) has
  a density of 1: a 1080p screenshot has the same 12 px text as a 360p one.
- **Fix 2: no exclusive fullscreen on macOS.** `Capabilities.windowModes` leaves out Fullscreen there; a request for Fullscreen is limited to Borderless
  (the closest thing, the whole screen) where that is offered, otherwise to Windowed. Borderless runs at the native resolution (3024x1964 here), so everything is
  sharp. Other systems keep exclusive fullscreen.
- **Checked:** on the real display, the overlay panel is exactly 515 px wide in windowed, borderless and a fullscreen request, and the fullscreen request renders at
  3024x1964; a test on a real GPU renders pictures of 640x360 and 1920x1080 and finds the panel exactly the same width; unit tests for the font height rules (density,
  scale, limits, nonsense input), the settings limits and the fullscreen fallback.
- **Not done:** making a 3D picture independent of the display scale is a game's decision; only the overlay follows it for now.

### Developer mode as one master switch, controls shown by the engine (follow-up)

- **`developer.enabled` (off by default) is the master switch of the visible developer tools.** While it is on, the engine shows the overlay, appends the list of
  the game's controls to the end of the window title, lists them in the overlay and reads the overlay key. While it is off none of that exists: the overlay key is not
  even read, so a released game carries no trace of it. `developer.overlay` (default true) now only says whether the panel is shown while the tools are on; F3 toggles
  it, and only then. `collectStats` stays separate, because a game may read `engine->stats()` without any visible tool.
- **Controls are declared by the game, shown by the engine:** `Engine::setControlHints(hints)` takes pairs of keys text and description ("W A S D", "move"). The
  text is free (not a `Key`) so it also fits mouse and gamepad controls and later bindings. The engine adds its own overlay key. The title suffix is added inside the window
  (`GlfwWindow::setTitleSuffix`), so the game keeps setting its own title and the hints are always appended, even if the game never sets a title.
  `Window::title()` (public) returns the title as shown, which also makes it testable.
- **Rebinding is not built yet; it is step 12.3.** The user decided that showing the controls and the overlay toggle belong to dev mode, and that rebinding can wait for the
  input settings in 12.3 (named actions, bindings saved in the settings file, a game able to override them). The hints are the seam: they will then come from the bindings.
- **The games' own dev shortcuts follow the same rule.** Collector's keys 3, 4, 5, 6, F5 and F9 work only in dev mode (they are not player controls), and the game prints
  how to enable it (`--devtools`, `mise run game-dev`, or `"developer": {"enabled": true}` in the settings file). The testbed has the tools on by default
  (`--no-devtools` turns them off).
- **Checked:** unit tests for the title suffix, the wrapping of the controls into overlay lines (entries never split) and the panel growing for them; API tests that the
  tools are off by default, that the overlay key does nothing then, that it toggles while on, and that declaring controls is safe (null, empty, a headless engine); Collector
  tests that the dev shortcuts do nothing while the tools are off; scripted runs of both programs in real windows with the validation layer on, printing the final titles:
  `Collector | Coins 0/8 | Lives 3 | Time 42.1s  |  [F3] overlay  [W A S D] move ...`.


## Anti-aliasing: MSAA (step 11.3)

- **What it does:** with `graphics.msaa` of 2, 4 or 8 every pixel is sampled several times at its edges and the samples are averaged, which smooths jagged edges.
  Measured on Collector at 4 samples: 7,674 distinct colours instead of 6,032 (the in-between colours at the edges), while the sky and the other pixels away from
  an edge stay exactly the same.
- **Rendering interface:** targets and pipelines have a sample count. `RenderTarget::samples()/setSamples()`, `Device::sampleCounts()` (bits: bit n set if n samples work),
  `PipelineDesc::samples` and `createOffscreenTarget(extent, samples)`. A pipeline must match the target it draws into; the null backend throws a clear error
  ("the pipeline was made for 1 samples but the target has 4") and counts the sample count of the last frame. Asking for a count the device does not support is an error;
  the engine limits settings before they get there.
- **Vulkan:** with more than one sample the scene is drawn into a multisampled colour image and a multisampled depth image (one of each per frame in flight) and resolved into the
  swapchain image (or the offscreen image) with a dynamic-rendering resolve attachment (`VK_RESOLVE_MODE_AVERAGE_BIT`); the multisampled contents are not kept (`DONT_CARE`).
  Counts come from `framebufferColorSampleCounts & framebufferDepthSampleCounts`, limited to 2, 4 and 8. A window target changes at the start of the next frame,
  when it makes those images again (the same path as a resize); an offscreen target is fixed when created, and `renderToImage` creates it with the current setting, so a
  screenshot looks like the window.
- **Renderer:** pipelines are made for one count, so `Renderer` compares the target's count with the one its pipelines were made for at the start of every frame, and when
  they differ waits for the GPU and makes the mesh pipeline again and drops the overlay (made again with the new count when next drawn).
- **Settings:** `graphics.msaa` (default 1 = off), `Capabilities::msaaSamples` and `supportsMsaa`, the helper `nextMsaaSamples` for an option button, JSON `"msaa"`. A wish is limited to
  the highest supported count that is not more than wanted (3 becomes 2, 100 the highest there is, 0 or less 1). Key 7 in the testbed and in Collector; `--msaa N` on both.
- **This Mac:** MoltenVK offers 1, 2 and 4 samples (8 is not offered), so the cycle is off, 2x, 4x, and a request for 8 is limited to 4.
- **Checked:** unit tests for the null backend's validation of sample counts, the mismatch error, the renderer rebuilding after a change (including the overlay),
  the clamping, the cycling helper and the file; API tests for capabilities and applying; a test on a real GPU for the extra edge colours with the rest of the picture unchanged;
  scripted runs of both programs in real windows through the sample counts and then through window modes at 4x, with the validation layer on and no messages.
- **Not done:** per-pixel (sample-rate) shading and alpha-to-coverage, memory-saving transient multisampled images, a resolve that is tone-mapping aware (that comes with HDR in 11.7).


## Lights: colour, intensity, point lights, ambient (step 11.4)

- **Components** (public, `Components.hpp`): `DirectionalLight` gained `color` and `intensity`; new `PointLight { color, intensity, radius }` takes its position from the
  entity's transform; `Scene::setAmbient/ambient` is the light that reaches everything. Light colours are **linear** values (not sRGB): the shader adds them up as
  light, and 1 is full brightness (more is allowed). `Scene::setPointLight/hasPointLight/pointLight` and `EntityRef::setPointLight`; scene files take `"light"` (direction,
  color, intensity), `"pointLight"` (color, intensity, radius) and a top-level `"ambient"`, with errors that name the file and the problem.
- **The defaults keep the old look.** The fixed lighting was `0.25 + 0.75 * max(dot(N, -L), 0)`. The defaults are now ambient 0.25 and sun intensity 0.75, so a surface facing
  the default sun is exactly as bright as before (a GPU test checks that the white floor is pure white at normal incidence, and that ambient alone gives 137 as sRGB).
- **Shader:** `light = ambient + sunColour * N.L + sum over point lights of colour * attenuation * N.L`, with `attenuation = window^2 / (d^2 + 1)` and
  `window = saturate(1 - (d / radius)^4)`: inverse-square fall-off that reaches exactly zero at the radius, so a light can be skipped beyond it. The vertex shader now
  passes the world position to the fragment shader. A light at the middle of a cube does not light the cube's own faces (they face away from it) but lights the floor around it.
- **Up to 16 point lights per frame** (the fragment shader loops over a fixed-size array in the per-frame uniform block). `gatherLights` picks the 16 nearest to the camera
  (distance, then entity id, so the choice is stable), leaves out lights with no brightness or no reach, and falls back to the default sun when the scene has none.
  Lights are per frame and per scene, not per object; per-object light lists, clustered or tiled lighting come much later if ever.
- **A shared shader include:** the per-frame block now lives once in `resources/shaders/include/frame.glsl`, `#include`d by `mesh.vert` and `mesh.frag` (glslc `-I`, and the
  shaders rebuild when it changes), so the two stages cannot disagree about the layout. This is the first part of the shader tooling planned for 11.5. `FrameUniforms`
  in C++ has `static_assert`s for the offsets and the size (704 bytes) of the std140 block.
- **Used by the games:** in Collector coins glow gold and hazards red on the floor around them (12 lights, within the 16), with a warm sun and a cool ambient light; the testbed has two
  coloured lights circling in front of the hearts (key 8 turns them off and on) under a dimmer sun.
- **Checked:** unit tests for the gathering (defaults, colour times intensity, ignored lights, the 16 nearest in order, stable ties, layout), scene file keys and errors, the null
  renderer; API tests for the components, the scene file and errors for entities that are gone; GPU tests that check the shader's numbers against hand calculations (full
  brightness, ambient only, black, a green lamp 1 unit above giving 187 as sRGB, fall-off with distance, a short reach, two lights adding, a light with no brightness);
  Collector tests for the glows, the removal of a coin's light with the coin, and the sun and ambient colours.
- **Not done:** specular highlights, shadows (11.8), light colours in sRGB for convenience, spot lights, lights that depend on the object's material (PBR, 11.6).

## Shader checks, GPU timing, debug drawing (step 11.5)

**What was built.** Three things that make later graphics work measurable and safe, plus the pieces they needed.

- **Shader reflection** (SPIRV-Reflect, fetched like the other dependencies, built as its own C library). At every pipeline creation the compiled
  shaders are compared with what the C++ side says it provides: vertex inputs against the vertex layout, vertex outputs against fragment inputs, bindings
  (set, binding, kind, stage, size of a uniform block) against the bind group layouts, push-constant size. A mismatch throws with a precise message
  instead of showing garbage on screen. `FrameUniforms` (704 bytes, std140) is `static_assert`ed and its size is checked against the shader's block.
- **Debug labels and GPU timing.** `VK_EXT_debug_utils` is enabled whenever it is available (not only with validation), so captures show the regions
  "Frame", "Scene", "Debug lines", "Overlay". A timestamp query pool per frame in flight is read back when its slot comes round, and the numbers reach
  `EngineStats::gpuPasses` and the overlay. **Honest limit:** Apple GPUs timestamp per render pass, so regions inside one pass read about 0 and "Frame" is
  the meaningful number. Real per-region times need separate passes, which arrive with 11.7 (HDR) and 11.8 (shadows).
- **Debug drawing.** `Engine::debug()` returns a `DebugDraw` with `line`, `box`, `boxBetween`, `sphere`, `circle`, `axes`, `point`. Shapes live for one frame
  (cleared in `endFrame`), are depth-tested against the scene without writing depth, and are capped at 65536 vertices (extra ones are dropped and counted).
  It is on only when developer mode is on and `developer.debugDraw` is true (default), so a shipped game pays nothing: callers can check `enabled()` first.
- **Small additions needed:** `CommandList::draw(vertexCount)`, pipeline `topology` and `depthWrite`, `debug.vert/.frag`, the shared `include/frame.glsl`
  (the frame's uniform block, so no shader repeats it).

**Used in the examples.** Collector draws the circles that decide touching (player, coins, hazards) and the arena bounds; the testbed draws axes, a box
around the hearts and a sphere around each light. Key `9` toggles `developer.debugDraw` in both.

**Deferred on purpose.** Render textures, automatic image-layout tracking and an ordered pass list were planned here but nothing needs them yet; they move
to 11.7, where the HDR target is the first real user. Building them now would be guessing at the requirements.

## Physically based materials (step 11.6)

**What was built.** A material is now described the way glTF describes one, so models import without losing their look.

- **Public API:** `TextureHandle`, `Assets::createTexture/loadTexture/findTexture` (with a `ColorSpace`: sRGB for colours, linear for data such as normals), `MaterialDesc`
  (base colour, metallic, roughness, metallic-roughness texture, normal texture and scale, emissive, occlusion and strength, `AlphaMode` opaque/mask/blend, cutoff,
  double-sided) and `Assets::createMaterial(const MaterialDesc&, name)`. The old `createMaterial(width, height, pixels ...)` and `loadMaterial` stay as shortcuts.
  `Vertex` got a `tangent` (Vec4, with a default so old `{position, normal, uv}` code still compiles), and `makeSphere` joined the header-only shapes.
  **Library version 0.2.0**, because a public struct grew.
- **Tangents:** a mesh that comes without them gets them when it is added (from positions and uvs; w is the mirroring sign, with green meaning "up in the picture" as in glTF).
  Meshes that bring their own (glTF files) keep them.
- **Materials on the GPU:** set 1 is now the material's numbers (a 64-byte uniform block, `MaterialUniforms`, checked against the shader by reflection) plus five textures.
  A slot without a texture shows a shared 1x1 stand-in (white colour, white data, flat normal), so the shader has no "is there a texture" branches and the number alone counts.
  Textures are shared: one picture in two slots, or in many materials, is uploaded once.
- **Shader:** Cook-Torrance (GGX distribution, Smith-Schlick geometry, Schlick Fresnel, `F0 = mix(0.04, base, metallic)`), normal mapping through the tangent frame,
  emissive added last, occlusion applied to the ambient light only. **Light units were kept:** a light amount already contains the factor pi, so a white surface under a white
  light of intensity 1 is still white and every earlier lighting test stayed valid; only the highlight is multiplied by pi to match. Ambient light gets a cheap
  analytic stand-in for reflections (Karis' environment BRDF approximation) until image-based lighting exists.
- **Transparency and sides:** four mesh pipelines (opaque or blended, back faces culled or drawn). Blended objects are collected, sorted far to near by distance to the camera
  and drawn after all opaque ones with depth testing but no depth writing. Back faces of double-sided materials flip normal, tangent and bitangent. Sorting is per object, not
  per triangle, which is the usual limit of this method (two interlocking transparent meshes can still be wrong).
- **glTF import** keeps the factors, all five textures (deduplicated per texture and colour space), sampler settings per texture, alpha mode and cutoff, double-sidedness and
  `KHR_materials_emissive_strength`. Primitives with no material get Lens' default (not metallic), because glTF's default of fully metallic looks black without an environment.
- **Scene files** can describe the same materials (`metallic`, `roughness`, `baseColor`, `normal`, `emissive`, `alphaMode` ...), see `docs/entities.md`.

**Examples.** The testbed has a showcase (a roughness sweep of plastic and gold spheres, a bumpy stone with a normal map made in code, a glowing lamp, a pane of glass in front of a
red ball). Collector's coins are half-metal gold with a glow of their own and the hazards glow a little: a full metal came out dark brown because there is no environment to reflect yet.

**Decisions and honest limits.**
- A generated "grid of spheres" glTF file as golden image was replaced by smaller, sharper tests: pixel tests with known values (a rough white metal under a head-on sun is exactly a
  quarter of the light; normal-map tilt towards and away from the light; green channel direction; occlusion only on ambient; mask/blend/cull behaviour; blend order independent of creation order)
  and an importer test that writes a glTF with every material feature and reads it back. The grid itself is in the testbed.
- Metals look dark until image-based lighting (later) gives them something to reflect. Lights alone only produce highlights.
- Only the first uv set is used, and `KHR_texture_transform` and other extensions are ignored.

### Collector gets real assets (follow-up to 11.6)

The game now loads what a shipped game would: **models** (`coin.glb`, `hazard.glb` from Quaternius via poly.pizza, CC0; `player.glb`, a glowing orb inside a glass shell, built by the
asset script) and **material pictures** (stone-block wall and a normal and roughness map for the floor, from ambientCG, CC0). `scripts/make_collector_assets.py` fetches the sources again and
rewrites only the *material* part of the downloaded `.glb` files (the originals were plain colours; ours say metal, roughness and glow); the geometry is untouched.

- **Objects with several parts:** a model is placed as one entity per part (the scene has no parent and child yet, that is step 12.1). The game keeps one root entity per object, which its scripts
  (spin, patrol, controls) and its point light use, and a small `Attached` script makes each part follow the root. Parts lag the root by at most one frame. When hierarchy arrives this script goes away.
- **Walls** are boxes with uvs counted in world units (`Palette::wallTileSize`), so a long wall shows more stones, not bigger ones. One mesh per wall size, reused.
- **Without the asset folder** (`--assets ""`, and most tests) nothing changes: cubes, plain colours, a generated grid. The game never needs the files to run.
- The orb's colour states (hit, won, lost) are lights of other colours on the core; the shell stays glass.
- Cost: about 10 MB of 1K textures in the repository.

## Native full screen on macOS (follow-up to the overlay fixes)

Exclusive fullscreen through GLFW switches the display to a lower, non-Retina mode, which is why Fullscreen had been removed on macOS (see "Fix 2" above). The player pointed out that the
window's own full screen (green button) renders normally: it is a different mechanism that keeps the display mode. So Fullscreen is offered on macOS again, **implemented as that native
full screen**: `internal/platform/window/MacFullscreen.{hpp,mm}` (the one Objective-C++ file, compiled by CMake as C++ with `-x objective-c++ -fobjc-arc`, only on Apple) calls `toggleFullScreen:` on the window
and listens to the system's enter and exit notifications.

- **It is asynchronous:** macOS animates the change (about half a second). `GlfwWindow` keeps `mode_` as the mode that is *wanted*, a `transitioning_` flag for a change we started, and settles
  everything when the notification arrives. A different mode asked for during the animation (a key pressed too soon) is carried out right after it, so no request is lost.
- **The player can change it without us** (green button, the system's keys): the notification updates the window's mode and the engine copies it into the settings each frame, so the
  settings never disagree with what is on screen.
- **Borderless to Fullscreen:** a window without a title bar cannot enter native full screen, so it gets its title bar and old place back first. Fullscreen to Borderless goes through windowed
  (leave full screen, then become borderless when the system says it is done).
- **Checked:** the scripted self-test goes through all modes with keys 50 frames apart (less than the animation), ends where it should, with 0 validation errors; a frame taken in native
  full screen is 3024 px wide, the display's native width. Only the notification logic is not unit-tested (it needs a real window).
- **Self-tests no longer touch the player's settings:** they now use a settings file in the temporary folder, emptied at the start. Before, they read and overwrote the per-user file, which made
  a run depend on what the previous run had saved (this showed up as a self-test that started in full screen).

### Why native full screen is faster than borderless on macOS (measured)

Same scene (testbed, MacBook Pro M4 Pro, 3024x1964 panel), frame 1500: borderless 119 fps with frame times between 6.6 and 16 ms (vsync on), 560 fps (vsync off); native full screen 120 fps flat
at 8.2-8.5 ms (vsync on), 945 fps (vsync off). Pixels explain 3 percent of that (full screen avoids the notch: 3024x1898). The rest fits the window server compositing a borderless window with the
rest of the desktop on every frame, while a full-screen window can be put on the display directly. Not verified in the window server itself, only by these measurements.

## Tests by layer and by class

The tests were three big files (`internal_tests.cpp` with 110 cases, `api_tests.cpp` with 67, Collector's with 56). They are now four layers, each its own executable
(unit, integration, api, end-to-end), with `tests/unit/` mirroring `internal/` one test file per class, Collector's tests the same, and `tests/support/` for the shared helpers. See
`docs/testing.md` for how they are run and written. Decisions and what they cost:

- **Every doctest case is a CTest test** (doctest's own discovery), so a failure names the case and `ctest -L unit -j8` runs them in parallel (about 3 seconds for ~490 tests). A
  case that is not found or does not pass exactly once is a failure, because a doctest filter that matches nothing otherwise "passes". The price: names must be unique, and tests
  must not share files (they use `writeTempFile`, which adds a random number to the name).
- **The rule "every class has a test file" is enforced** by a check in the test run (`cmake/CheckTestFiles.cmake`), also for Collector. It checks that a file exists, and
  coverage (`scripts/coverage.sh`) shows how much of it the tests run: about 90 percent of `internal/` by the unit tests alone.
- **What writing the missing tests found:** `Scene::find` returned the newest entity of a name instead of the first (fixed); a GPU timing test destroyed resources the GPU still used
  (validation reported it; fixed); two Collector cases had the same name.
- **Vulkan classes are tested on a real GPU** and skip where there is none. The window classes use a window that is never shown. Windows and macOS full screen are not exercised end to end
  by the unit tests (the self-tests do, with `-DLENS_E2E_WINDOWS=ON`).
- **End to end** now includes a golden picture of the demo scene (compared with a tolerance), an installed Lens used by a separate CMake project, and the programs run headless. The
  install test found that the installed library does not carry the Vulkan loader with it (the parked item of phase 10); the test tells the program where the loader is.
- Not done: Linux and Windows have not run any of this. Mutation testing and sanitizer builds are not set up (listed under "Alongside the phases").

## Engine structure: one responsibility per part (Track A, 2026-11-25)

`EngineImpl` had grown into one object that created the window, chose the backend, probed the GPU, limited and applied the settings, built the overlay, sampled the slow statistics and
kept the clock. It is now a thin public face over parts that each have one job. Nothing the player or the game sees changed (the golden picture and every test are the same).

| Part | The one thing it does | Does not do |
|---|---|---|
| `Bootstrap` (`bootstrap()`, `Subsystems`) | knows the order the parts are made in, and connects them | run anything |
| `BackendSelector` | turns "Vulkan / Null / Auto" into a device, with the fallback | know what the device is for |
| `CapabilityProbe` | asks the device, target and window what the machine supports | change anything |
| `SettingsController` | limits settings to the capabilities and puts them into the window, target and device | decide when settings change |
| `StatsRecorder` | records what a frame produced, and samples memory and CPU once a second | show anything, or do the averages (`StatsCollector`) |
| `DeveloperTools` | the overlay, the list of controls, debug shapes, frame rate in the title | decide the settings |
| `FrameLoop` | frame counter, time, delta time, the request to quit | do any work in a frame |
| `EngineImpl` | forwards the public calls, and runs a frame in order | decide anything the parts decide |

Decisions and what they cost:

- **The render target is made before the assets.** The capability probe needs it (the vsync modes), and the anisotropy ceiling needs the probe and must be set before the first
  texture, so the order changed from "assets, scene, target, renderer" to "target, settings, assets, scene, renderer". Behaviour is the same; the full test suite and the window tests pass.
- **`Subsystems` lists the parts in creation order**, so C++ destroys them in the opposite order, also when creating one fails halfway. `EngineImpl` moves them into members declared in the same order.
- **`EngineConfig` is now four groups** (`window`, `device`, `clock`, plus `headless` and `settings`): what is chosen once at creation is no longer mixed with what can change later.
  `showFrameRate` is gone from it: showing the frame rate is a developer tool the game may switch at run time, so it is the setting `developer.frameRateInTitle` (also in the settings file).
  It works without `developer.enabled`, like `collectStats`. This breaks the old field names on purpose; there is no compatibility layer (the engine is still being made, and the only
  game is the Collector testbed).
- **Not changed, on purpose:** the order of a frame in `EngineImpl::beginFrame` and `endFrame` stays in one place, because the order is the engine's decision.
- The new classes are logged like all of `internal/` (written by hand: `scripts/instrument_logging.py` needs libclang, which is not installed here) and have a unit test file each.

## Tooling: end-to-end tests as real tests, presets, tools/ (Track C, 2026-11-25)

The end-to-end tests were `add_test` lines judged by regular expressions, helped by Python scripts (`image_diff.py`, `render_and_compare.py`), a bash script for the demo
(`selftest.sh`, with two environment-variable hooks in the demo) and a CMake script for the install check. They are now doctest cases like every other layer:

- **`lens_e2e_tests`** (`tests/e2e/*.test.cpp`, label `e2e`) starts the built programs with `tests/support/process/Process.hpp` (posix_spawn, or CreateProcess on Windows: written, not yet run
  there), which brings back the exit code and everything written to stdout and stderr. Assertions are on the output and the files, not regular expressions in CMake. The golden picture is
  compared in C++ (`tests/support/compare/ImageDiff.hpp`, same tolerance as before) and is rewritten with `LENS_UPDATE_GOLDEN=1` (`mise run golden:update`). The install-and-use check is a test case
  that runs `cmake`. The helpers have tests of their own (`TestSupport.test.cpp`). The exports check stays a CMake script: it looks at a file, not at a program run.
- **The window tests** are `tests/e2e/window/`, a second executable built only with `-DLENS_E2E_WINDOWS=ON`, label `window`. The demo got a `--selftest` option like Collector and the
  testbed, replacing the two environment hooks. They check for validation messages in the output, and that the swapchain was recreated.
- **`CMakePresets.json`** (debug, release, window, coverage, ci, with build and test presets) is the one place that says how things are configured; `mise.toml` and the CI call it.
  The CI workflow no longer repeats the options.
- **Coverage** is the CMake target `coverage` (`cmake/Coverage.cmake`) instead of a shell script, and works the same with the LLVM tools on Linux.
- **`scripts/` is `tools/`**, with a README. Removed as obsolete: `capture.sh` and its helpers `ppm2png.py` and `compare_ppm.py` (the Vulkan screenshot layer; the engine writes its own
  pictures now, `renderToFile`), `selftest.sh`, `coverage.sh`. `mise run tools:setup` makes `.venv` with the pinned libclang for `instrument_logging.py`; the asset generators need
  nothing but Python. Older sections of this file mention the removed scripts: they describe what was done at the time.
- **Checked:** all tasks run through mise; 545 tests pass on the debug and the release build, the 3 window tests pass, and the instrumenter finds nothing left to instrument in the code
  written by hand during Track A.

## Entities, the Game and an engine that runs the program (Track B, 2026-11-25)

Before, a game wrote `main`: it made an engine, wired window options, settings files and scripts by hand, and ran the loop. Now the engine runs the program and the game only writes its
own logic (the model of Unity and Unreal, with C++ means). Decisions and what they cost:

- **`Script` is gone, `Entity` replaces it.** A class derived from `Lens::Entity` (hooks `onStart`, `onUpdate`, `onDestroy`; `transform()`, `scene()`, `input()`, `deltaTime()`, `time()`,
  `destroy()` as members) is the behaviour of one scene entity. An entity has at most one object (the old `Script` could be several per entity; combine behaviours inside a class).
  The ECS handle that used to be called `Entity` is now `EntityId` (and `NullEntityId`), everywhere. No compatibility layer, by design.
- **No reflection, a macro.** `LENS_ENTITY(Type)` is a global object whose constructor calls the exported `registerEntityType` before `main()`; `LENS_GAME(Type)` does the same for the one
  `Game`. A frame never looks anything up by name, it calls virtual functions. A type's name is its class name. Each engine asks its own registry first, then the process-wide one,
  so `Engine::registerEntity` still works for one engine (tests, plugins loaded later). The cost: the registration object must be linked into the program (a static library's unreferenced
  object file is dropped), which `lens_add_game` and its documentation say; and the registry is a process-wide global.
- **Scene files say `"type"`**, not a `"scripts"` array; the other keys of the entity that the engine does not read go to the object as `Properties`. The old key is refused with a hint.
- **`Lens::runApplication` is the program** (`Application`): options (`CommandLine`), the project (`lens.json`, `ProjectConfig`, strict about unknown keys), the player's settings file in the user's
  settings folder (`UserDirectories`, which moved here from Collector), the engine, the start scene, the loop, `--frames`, `--screenshot`, the exit code (0, 1 for a failure, 2 for a wrong command
  line). The generated `main` of `lens_add_game` passes the project file's place as a default for development builds. The engine now owns the settings file (`EngineConfig::settingsFile`,
  `Engine::saveSettings`, `loadSettings`); a damaged file is ignored with a note instead of stopping the game.
- **The `Game` hook** is optional and has `onOption`/`usage` (its own command line), `onConfigure` (change the engine's configuration before it exists: Collector's self-test uses it to get a
  settings file of its own), `onStart`, `onUpdate`, `onShutdown`. The engine releases the game before the engine goes away, however the run ends. Collector's old `Game` class is `Round`
  (the name was taken). Hooks must not let exceptions out of the game's module.
- **Examples:** hello is one Entity class, a scene and a project file; demo, textures and Collector are games the engine runs; `lens_offscreen` and `lens_inspect` stay tools with a `main`.
  The environment variables of the demo are replaced by the engine's options (`--backend`, `--fixed-time`).
- **Checked:** `tests/e2e/consumer` is built against an installed package with `lens_add_game` and run (a game with no `main`), next to the old program that uses the engine directly.
  Unit tests for the new classes, API tests for `LENS_ENTITY` through the real shared library, 599 tests in all; debug, release (warnings as errors) and the window tests pass.
- **Not done:** a second `Game` or several entity types with the same name are not detected (the last registration wins); Windows and Linux have not built any of this; exceptions
  thrown by a game's hooks are caught by the application as a safety net, but crossing a shared library boundary with them is not something to rely on.

## HDR and tone mapping (11.7, 2026-11-25)

Until now the lighting wrote straight into the 8-bit image that is shown, so anything above 1.0 was cut off (two lamps on one surface, a strong emissive, the sun on a bright colour
all became flat patches). The scene is now drawn in 16-bit floating point and a last pass brings it into the picture.

- **The frame is a list of passes:** `Scene` (meshes and debug lines, into the HDR render texture), `Tone mapping` (that texture read into the target through an exposure and a curve; one
  full-screen triangle with no vertex data, `VertexLayout::none`) and `Overlay` (on the target, so it is never tone mapped). The GPU timings and the null backend's counters show the
  three regions and the extra pass.
- **Render textures (rhi).** `RenderTexture` is a texture that a pass draws into (`CommandList::beginRendering(texture, ...)`) and a later pass reads through a bind group. Its images
  are the read image, a multisampled image when it is anti-aliased (averaged into the read image when the pass ends, which is what makes the average happen in HDR) and an optional
  depth image. Layout changes are the backend's: begin makes the texture drawable (from undefined, since it is cleared), end makes it readable; the barriers order a pass after earlier
  frames that still read the texture. The null backend enforces the same rules (no reading while it is drawn into, none before anything was drawn, formats and sample counts of the
  pipeline match the texture) and an unused-after-destroy bind group is refused.
- **MSAA moved from the targets into the Renderer** (decided with you: a setting lives with whoever owns the thing it configures; vsync stays with the swapchain, anti-aliasing is how
  the scene is rasterised). `RenderTarget::samples/setSamples` and the multisampled images of the window and offscreen targets are gone; `Device::createOffscreenTarget` takes only a size;
  `Renderer::setSamples` is what `SettingsController` calls. The window target still has a depth image that nothing uses now (the overlay and the tone mapping have no depth test): worth
  removing later. When the scene image is made again (window resize, new sample count) the Renderer waits for the GPU first.
- **Settings:** `graphics.exposure` (stops, -8 to 8, default 0) and `graphics.toneMapper` (`ACES` default, `Reinhard`, `Neutral` = Khronos PBR Neutral, `Linear` = cut at 1, for comparing),
  in the settings file and limited like the others. Collector has keys `8` (exposure) and `0` (curve); the testbed has `0` and `F6`.
- **The curves exist twice:** in `tonemap.glsl` and in `ToneMapping.cpp` (the tested, written-down version). A GPU test draws known HDR values through the real shader for every curve
  and several exposures and compares the pixels with the C++ one (within 2 of 255), so the two cannot drift apart. Without a GPU that test skips.
- **The look changed on purpose.** With ACES by default the demo has a little more contrast and a deeper background; the golden picture was regenerated (`mise run golden:update`).
  The tests that compare exact light values (the material and light picture tests) ask for `Linear` explicitly, because a curve changes every value.
- **Not done:** output to HDR displays (10-bit, EDR), auto-exposure, bloom (the floating-point image is what they need), and a render scale. Memory: the scene image is 8 bytes a pixel
  (and 8 more per sample with anti-aliasing), about twice what the colour image cost before.

## The HDR switch and shadow maps (11.8, 2026-11-25)

**HDR on/off (`graphics.hdr`, on by default).** Off, the scene image is `Rgba8Srgb` instead of `Rgba16Float` (half the memory) and the tone mapping pass uses the linear curve with no
exposure, because whatever was above 1 is gone by then; it looks as the engine did before 11.7. The Renderer makes the scene image and the mesh and debug pipelines again when the format
changes (it waits for the GPU first). Collector key `2`, testbed `F7`.

**Shadows of the sun.** One directional light, one shadow map, `graphics.shadows` = off / low / medium / high (1024, 2048, 4096 pixels; default medium).
- **A shadow pass before the scene.** Every drawn mesh that is not see-through (blended materials do not cast) is drawn from the sun into a depth-only render texture, with its own
  pipeline (positions only, no colour, no bind groups: the per-object matrix `lightViewProjection * model` is the push constant, so the pass never binds the texture it draws into).
  The pass list is Shadows, Scene, Tone mapping, Overlay. Without shadows the map is one pixel, cleared once, so that it can still be bound and read.
- **Depth textures (rhi).** A render texture with no colour format is a depth texture: its depth image is what shaders read (usage depth-attachment and sampled; the pass stores its
  depth, and ends by moving it to the read layout). It needs a depth format and one sample. The pipeline for it has no colour attachment (`colorFormat Undefined`).
- **The sun's view is fitted by `ShadowMath`** (pure, tested): an orthographic box around the sphere of everything that casts, along the light's direction. The sphere does not change when
  the light turns, and the centre moves in whole pixels of the map so edges do not shimmer when things move. The depth bias and the normal offset follow the size of a pixel.
- **The shader** (`mesh.frag`) looks the point up in the map (moved along its normal by the offset), compares the stored depth with its own less the bias for a 3 by 3 block of pixels, and
  takes the mean, so edges are soft; points outside the map are lit; only the directional light is shadowed (point lights are not). The frame uniforms grew by a matrix and four numbers.
- **The comparison is done in the shader, not by a comparing sampler.** The first version used `sampler2DShadow`, and the validation layer on macOS (MoltenVK, a portability device) said
  "sampler comparison not available": comparing samplers cannot be used in an ordinary descriptor there. A depth read through a plain nearest sampler and compared by hand is the same
  result and works everywhere. (Found by the window tests, which fail on any validation message; the unit tests print such messages but do not fail on them.)
- **Not done, on purpose:** cascades (a big world gets one map for all of it, so shadows get blurry; the fit is the whole scene, not the part the camera sees), shadows of point lights,
  alpha-cut shadows (a masked material casts a solid shadow), soft shadows by distance (the blur is a fixed block), and a shadow map that is not recreated on the quality change in the
  middle of a frame in flight (it waits for the GPU, which can show as a hitch). The default look changed again (shadows are on): the golden picture was regenerated.

## Image-based lighting (11.9, 2026-11-26)

**Opt-in.** A scene has no environment until it calls `Scene::setEnvironment` (or its scene file has an `"environment"` key); then nothing in the old pictures changes (the golden picture stayed as it was).
`graphics.environment` (default on) is the player's switch: off, the environment is ignored as if the scene had none (the ambient colour lights things, the background is the plain colour). Collector sets
a sky and has key `F6`.

**What an environment is.** `Environment` (internal) = where it comes from (`SkyDesc` colours, or a picture), the nine spherical-harmonic numbers of its light for surfaces (worked out on the CPU when it is
made: `projectSky` on a 64-row grid, band factors and 1/pi folded in, so the shader only sums nine products), and two cube render textures on the GPU (Rgba16Float): the sky (256, drawn as the background and
read to blur) and the blurred copy (128 with 6 levels, one per roughness from 0 to 1).
- **Built once on the GPU.** `EnvironmentBuilder` draws it as passes the first frame that has the environment in the scene: the six faces of the sky (a procedural shader `envsky`, or `envequirect` turning
  the picture into the cube), then every face of every level of the blurred cube (`envprefilter`: GGX importance sampling with 128 well spread samples, the very brightest light cut at 64 so one bright spot
  does not speckle a level). Each pass draws one full-screen triangle with no vertex data. A scene with no environment binds a 1 by 1 black cube, cleared once, so the groups are always complete.
- **The sun is not in the sky.** The sun is the scene's directional light; the sky has only an optional soft haze (`sunGlowStrength`, a power-8 lobe) so that the two do not count the sun twice.
- **Pictures** are uploaded as they are in the file (RGBE, four bytes a pixel, in an `Rgba8Unorm` texture read without blending) and turned back into light in the shader, blending the four nearest pixels there;
  the CPU reads the same bytes for the nine numbers. Only the format of stb's `stbi_loadf` is read (Radiance .hdr).
- **Lookups in `mesh.frag`:** the diffuse part is the nine numbers times the diffuse colour; the shiny part is the blurred cube at the reflection direction, at level `roughness * lastLevel`, times the same
  environment term as before. The cube is declared in `mesh.frag` only (the reflection check counts any declared binding as used); the skybox cube in `sky.frag` only. Frame uniforms grew to 512 + 32 * 16
  bytes (camera position, environment parameters, the inverse view-projection for the background, nine numbers).
- **The background** is a triangle drawn after the opaque meshes, at the far end of the depth range, so it shows wherever nothing nearer was drawn, and before the blended ones.
- **Faces:** the cube face directions are the graphics APIs' table (+X, -X, +Y, -Y, +Z, -Z); a test looks up, level and down, and four directions of a picture, in real pictures.
- **Not done, on purpose:** a roughness-dependent environment BRDF lookup (the same approximation as the ambient one is used), box or local reflections, rotating or switching environments at run time with
  a blend, reading anything but Radiance .hdr (EXR), and drawing the sun as a disc. The cubes are not freed when no scene uses them (they live as long as the assets).

## Audit and refactoring (2026-11-26)

A full technical review of the code (architecture, code quality, SOLID and patterns, simplicity, build and tooling) was carried out, and the findings were worked
off in phases, each committed after debug, release and sanitizer builds all passed (699 tests at the start, 795 at the end). Nothing was pushed. Decisions, with
what was left out on purpose:

- **Sanitizers first.** A `sanitize` preset (AddressSanitizer and UndefinedBehaviorSanitizer) found three real bugs on its first run: `LENS_RETURN` kept a reference to a
  `std::clamp` temporary (undefined behaviour in every Debug build, in the overlay font height and the ACES curve), the shader checker read past a short or invalid
  SPIR-V blob, and a test counter was destroyed before the scene that counted into it. The first of these is one more reason the per-function logging went.
- **Build and tooling streamlined.** Three presets instead of six; the window tests need no build tree of their own (label `window`, skipped by the other presets);
  coverage removed (clang only, not used); the root `CMakeLists.txt` went from 286 to about 140 lines, with the rest in `cmake/Dependencies`, `Shaders`, `Install`,
  `LensTesting` and `examples/`; the version is read from `Api.hpp`; shaders are found by a glob; six mise tasks instead of twenty-six. *Not done:* a shared
  `FETCHCONTENT_BASE_DIR` (it would break the separate build trees), CI dependency caching (little value for one developer), a Doxygen config.
- **Logging at boundaries only.** 1,266 per-function lines (9% of `internal/`) became about a dozen `LENS_LOG` lines where something is created, loaded, changed or caught.
  Alternative considered: keep tracing but generate it with an RAII macro; rejected, because a debugger or profiler does that job and the lines hid the code.
- **One table per fact.** `EnumNames.hpp` has the file and command-line names of each enumeration (the four hand-written `switch` functions and readers, and the
  backend name parsed in three places, became one table each); `SettingsImpl` has one list of fields that drives both reading and writing the settings file;
  `Settings.hpp` computes the length of each `next...` cycle from the last enumerator. The display names the game shows ("ACES", "LOW LATENCY") stay separate: they are
  interface text, not file keys.
- **Small helpers and constants.** `textOf`, `rgbaByteCount`, `readJsonFile`; `Lens::pi` instead of three copies; names for the glTF OpenGL numbers, the overlay
  thresholds and colours, the entity defaults and the screenshot size. `loadSceneFile` (150 lines) is a `SceneReader` with one method per kind of entry.
- **Threading.** Every call into the engine comes from the thread that made it (`threading.md`). Debug builds check it at the entry points that change something
  (`ThreadGuard`) and abort with the call's name. *Not done:* checks on getters, and multi-threading itself (planned, with its own rules).
- **Typed components.** `Scene` lost its per-kind virtual functions; the kinds are `ComponentKind` values, so a collider is one more value and not new functions. The
  alternative, user-defined component types, was rejected: it needs runtime-sized storage and physics does not need it.
- **Asset lifetime.** Generation handles, `release` with destruction a few frames later (no GPU wait), loads shared by file and options, a material holding its textures
  and a model its meshes and materials, a duplicate name an error. Releasing a texture that a live material still uses is *allowed* (the material keeps it alive); the
  alternative, refusing it, was dropped because it adds an error path for no safety. A known limit, written in `assets.md`: references are counted, not attributed, so a
  user who releases more often than they loaded takes a reference that something else holds.
- **No API versioning.** Decided: the API is in development and only the author uses it, so headers change freely and every consumer is updated in the same commit.
- **Renderer in passes.** `RenderSettings` (one struct, one call, replacing two hand-copied lists of setters), `ShadowPass` and `ScenePass`; `Renderer.cpp` went from
  440 to about 200 lines and `drawFrame` reads as the list of passes. The remaining `waitIdle` calls (resize, anti-aliasing, HDR, shadow quality, a new environment)
  stay: they run on rare, user-triggered events, and a deferred-destruction queue for render resources would trade a few milliseconds there for a risk of GPU
  use-after-free that shows up only on real hardware. Asset release, the case that mattered, is deferred.
- **Dependencies inverted.** `SettingsController` takes a `Window*` and a one-function `RenderSettingsSink` instead of `GlfwWindow` and `Renderer`; its window logic is
  tested with a fake window. That found a real bug: a window size asked for while the window was borderless or fullscreen was recorded but never given to the window, so
  going back to windowed showed the old size. `EntityObject` holds a `unique_ptr` with a releasing deleter instead of 40 lines of move code.
- **Window modes testable.** `GlfwWindow::setMode` was the one state machine with no test. Its logic is now `WindowModes`, which issues commands to a `WindowSystem`; a
  recording fake replays every transition, including the macOS ones (a key pressed during the system's animation, the green button). Two deliberate breakages of the
  logic were confirmed to fail the tests. The three real-window tests pass on the refactored code.
- **Loaders survive damage.** `LoaderRobustness.test.cpp` damages valid scene, glTF (text and binary), PNG, HDR, settings and project files and command lines in seven ways
  with a fixed seed (400 each by default; `LENS_FUZZ_ROUNDS` and `LENS_FUZZ_SEED` for a long search). A 20,000-file search under the sanitizers found four problems in
  the glTF importer, all fixed: misaligned accessor data (cgltf reads it as it is), indices past the last vertex used before they were checked, sampler numbers loaded as
  enumerators that are not, and the same misalignment inside `cgltf_validate`. It is seeded mutation testing, not coverage-guided fuzzing: the Apple toolchain here has no
  libFuzzer runtime.
- **Skipped on purpose.** A stopwatch class for the statistics (it would remove two variables and add a class); moving `--devtools` and `--msaa` into the configuration
  before the engine exists (the settings file is read on top of the project's settings, so the command line must come after it); making destruction of entities always
  deferred (a behaviour change for little gain); the `RenderTarget` no-op defaults (an honest null-object design, not a smell).
- **Windows.** Tracked as a low-priority goal in the roadmap. Not built or run by anyone; the CI job exists to show what is missing and may fail.
- **A regression of my own, caught by the window tests.** Moving the "Swapchain recreated" message from standard output to the log made the demo's window test fail,
  because it looked for the text in the program's output. The test now asks for the info log on the console. Lesson kept: the window tests are not part of the default
  run, so run `mise run test window` after touching the window, the swapchain or what the programs print.

## Scene hierarchy (12.1, 2026-11-26)

- **`Transform` stays the local transform.** The hierarchy is a separate internal part, `Hierarchy { parent, children }`, made when an entity gets a parent or a child;
  an entity without one is a root. So every `scene.transform(e)` in the code, the tests and the games kept its meaning, and the public struct did not change.
  Alternative: a `Parent` field inside `Transform`; rejected, because `Transform` is copied by value all over (the debug drawing takes one) and a parent does not belong to a
  value that is passed around.
- **The world matrix is worked out when asked for**, by walking up the chain and multiplying. The renderer (meshes, shadow casters, point lights, the camera) asks for every
  drawn entity each frame. Alternative, which the first plan had: a pass after the entities' updates that fills a cache with dirty flags. Not done because depth is small
  (a model is three or four levels), a cache has to be invalidated by every write to a `Transform` (which is a plain reference, so every write would have to go through the
  scene), and there is no measurement asking for it. If a profile ever does, the cache goes inside `worldMatrixOf`, nowhere else.
- **`setParent(child, parent, keepWorld = true)`**, like Unity's `SetParent(worldPositionStays)`: hanging an entity under something does not make it jump. `EntityRef::setParent`
  has the same default; when you set the parent's transform first and then the child's own numbers, say `false`. (A first version of the picture tests tripped on exactly
  this, which is the cost of the default; the alternative, always keeping the numbers, would make "pick the coin up into the player" jump.) A loop is refused, with a message.
- **Destroying a parent destroys its subtree, children first**, each with `onDestroy`. A child's own `destroy` takes it out of its parent's list, so lists never hold
  an entity that is gone. `destroyLater` goes through the same path.
- **A model is a hierarchy.** The importer keeps every node (parents before children, whatever order the file lists them in), its own matrix and the meshes it carries;
  `ModelData::parts` still holds the meshes with their world matrices (`Assets::modelPart` is unchanged). `instantiate` makes a root and one entity per node; a node with
  one mesh carries it itself, a node with several gets a child entity per mesh. The count changed (a root and the empty nodes are entities now), and `instantiate` has a name
  for the root (the file's name by default). Empty nodes are entities because later steps need them (colliders and attachment points often sit on empty nodes).
- **Collector** lost `Attached` (a script that copied a transform every frame and lagged one frame behind). A model is one root, sized to the game; the player, coins and hazards
  move the root, and picking a coin up destroys it with everything below.
- **Not done, on purpose:** a world-matrix cache, hierarchy changes during `forEach`, cameras that inherit scale (a camera under a scaled parent uses the rotation and position
  of the world matrix only), directional lights that rotate with their parent, and `lens_inspect` printing a tree (it prints the parent of each entity).

## Text and HUD: the canvas (12.2, 2026-11-26)

- **A public `Canvas`, immediate, like `DebugDraw`** (`engine->canvas()`): `rect`, `text`, `measure`, `size`. It records what the game draws; the renderer draws it in the
  overlay's 2D pass, before the developer overlay, and the canvas is cleared when the next frame begins. Alternative: a retained scene of widgets; not done, because a
  game's HUD changes every frame anyway and a retained tree adds ownership and update rules for no gain at this size.
- **Cleared at the start of the next frame, not at the end of the frame.** The first version cleared in `endFrame`, as the debug shapes are, and Collector's `--screenshot`
  (made after the last frame) had no HUD. Clearing when a frame *begins* (after the check that the engine is quitting, so the last `beginFrame`, which returns false, does
  not clear it either) keeps the last frame's canvas for a picture made after it. The debug shapes still have the old behaviour; they would have the same problem.
- **Screen units, not pixels.** Layout is in the window's units, and the engine multiplies by the pixel density (`contentScale`) when it bakes and draws, so a HUD is the
  same size on a Retina screen and an ordinary one. In an engine without a window a unit is a pixel and the screen is the size the settings ask for (at least 160: the
  settings clamp the window size). A picture made with `renderToImage` fits the canvas to the picture (`min` of the two ratios, top left anchored): a screenshot of a
  window-sized picture is exact, one of another size is a scaled copy. Alternative: draw the canvas in picture pixels; rejected, because a game lays its HUD out once.
- **Fonts: every size on demand, one atlas.** `FontFace` is a checked TrueType file (shared, immutable, an id of its own), `OverlayFont` is one face baked at one pixel
  height (the class the overlay already had, now for any face, with an advance per character so proportional fonts work), `FontBank` keeps the bakes (at most 32 kept
  while unused), and `OverlayRenderer` stacks the pictures of every font in use in one texture, so a frame is still one draw. Needing a new size makes the atlas again
  (a `waitIdle`, once per new size); a size that animates every frame would make it every frame, so sizes are whole pixels and capped at 256. The atlas keeps what it had,
  as far as it fits in 8192 pixels, so alternating between sizes does not rebuild. A font that does not fit is not drawn. Alternatives: a glyph cache that packs letters
  as they are first drawn (needs a texture update in the rendering interface, which does not exist), or signed-distance-field text (one bake for all sizes, but soft
  corners and a shader; not needed for HUD sizes).
- **`Assets::loadFont` and `FontHandle`**, with the other assets' rules (shared by file, `release`, names, `find`). A released font does not break text: a canvas item holds
  the face it was written with, and a handle that finds nothing is the engine's font. The default is Roboto Mono, which is monospace; there is no proportional font in
  the library (the only licensed font in the repository), so a game that wants one loads it.
- **Fonts are trusted like code.** `stb_truetype` reads whatever it is given and `assert`s on damaged glyph data (a bug report, not a defence: its README says it is not for
  hostile fonts). Changes: the assert is redefined to throw, so damaged glyph data that is noticed is an error; `FontFace` checks the table directory before stb sees the
  font (every table inside the file, the tables letters need present), which refuses cut-off and obviously damaged files. A font damaged *inside* a glyph or in the
  cmap is not caught: a mutation test of the font (like the other loaders have) crashed on its first run and was replaced by one that cuts the file short at every length.
  Writing a validator for the whole glyph format was judged out of proportion for a file the game's author chooses.
- **Collector's HUD** is a pure layout (`layoutHud`, `layoutNotice`: tested without an engine) drawn by `Round::drawHud`: a bar with coins, lives and time, a dimmed screen
  with the result, and the sentence about the last settings key at the bottom for three seconds. The window title keeps the project's name; the status string stays for
  the console and the tests.
- **Not done, on purpose:** images and icons on the canvas (the natural next step: the draw would batch by texture), lines, rounded rectangles and borders, text that wraps or
  is clipped to a width, characters beyond ASCII, kerning, and a layout or widget system (buttons and menus wait for the input work in 12.3).

## Input: gamepads and actions (12.3, 2026-11-26)

- **Two layers.** `Input` stays the raw state (now with gamepads, more keys and the side mouse buttons); `Actions` is the layer games use. Alternative: only `Input` with
  helpers; rejected, because "the player can change the keys" needs a name between the game and the key, and every game would write that layer again.
- **Gamepads are polled, and arrive through the same sink.** GLFW has no gamepad events, so the window reads `glfwGetGamepadState` for the 4 slots once per frame and sends
  button and axis events to the `InputSink` (and connect and disconnect when a slot changes). Everything behind the sink (the dead zone, the actions) is then testable
  without hardware, which is how every test of it works; the GLFW polling itself is only run by hand. Only controllers in GLFW's database count, so a button is always
  the one the Xbox layout says. Triggers are changed from GLFW's -1 to 1 into 0 to 1. A stick's vertical axis keeps GLFW's direction (up is -1), like a screen position.
- **The dead zone is the input's**, scaled so the full range is kept, per axis (not radial: a stick that is pushed diagonally keeps both axes, and a radial one would round
  the corners, which a game can do itself with `Actions::vector`).
- **Actions are worked out once per frame** at `beginFrame`, from the input that came in, and kept: the same answer wherever in the frame it is asked, and a tap that is over
  before the frame is read still counts (the input's own edges are used for buttons). Alternative: asking the input each time; rejected, because an axis from a stick, a key
  and the mouse needs a single place that sums them, and "pressed" needs the last frame's state, which the action must remember anyway. The cost: a game that asks before the
  first frame gets false, and tests must run a frame (`beginFrame`) after feeding events.
- **Handles and strings.** `define` returns an `ActionHandle` (an index; actions are never removed, so the generation is always 1), and `find` by name exists for tools. The
  handle is the fast path and cannot be misspelled after the first use.
- **An axis adds, within -1 to 1, except the mouse.** Keys, buttons and sticks are bounded together (the d-pad and a key pressed together are not twice as fast); the mouse is
  a distance in pixels, so bounding it would make mouse-look mean nothing, and it is added on top. A button bound to a trigger or the wheel is down from half way.
- **Rebinding is a state in the actions** (`startRebind`, then the next press), not a callback: a menu starts it and looks at `rebinding()`. The press that answers is hidden
  from the actions of that frame (otherwise rebinding "jump" to R would also restart the round), but what is held stays held. A stick held at the start must come back first.
  For an axis a key keeps the slot's direction, and a stick gets the sign that makes pushing it that way do what the slot does. Escape cancels, so Escape cannot be bound by
  rebinding (it can with `setBindings`).
- **The settings file keeps only differences** from the game's defaults, under `input.bindings`, as text (`key:Space`, `padaxis:LeftX+`, `*2.5` for another scale). A game
  that changes a default is not held to the old one; a binding of an action the game does not have (yet, or any more) is kept and written back, so loading and saving
  never loses what a player chose. The bindings are not part of the public `EngineSettings` struct (they are a list of unknown length and the struct is plain data); they live
  with the actions, and `Engine::saveSettings` and `loadSettings` carry them. The free `saveSettings(settings, path)` does not.
- **Settings:** `input.mouseSensitivity` (0.05 to 20), `invertY`, `gamepadDeadZone` (0 to 0.9), read and written by the one table of fields, limited by `clampSettings`, and put into
  effect by the `SettingsController` (which was given the input and the actions for it).
- **The list of controls comes from the actions** that have a description ("A D move sideways"), made again whenever actions or bindings change (a revision number, checked
  at the start of each frame), shown before the game's own hints. Collector's hint for W A S D, R and Esc is gone from its code.
- **Not done, on purpose:** text input, key combinations, vibration, touch, and defining actions in `lens.json`. A mutation test of the settings file now covers the bindings
  too (20,000 damaged files pass).

## Physics, levels 1 and 2 (12.4 and 12.5, 2026-11-26)

- **Done together.** The roadmap split queries from collision and kinematic movement; they share the `Collider`, the shape tests, the groups and the debug drawing, and level 2 needs sweeps,
  which level 1 would have left out, so building them apart meant designing the collider API twice. Rigid bodies (12.7) stay separate: a third-party library, a fixed-step simulation and a
  different kind of problem.
- **`Collider` is a part in world space**, taking the entity's world matrix (so it follows the hierarchy) and its full scale; sphere and capsule take the largest scale so they stay round.
  Alternative: a collider that ignores scale; rejected, because a scaled model is the normal case in this engine (Collector sizes its models by their root).
- **Everything is built on the signed distance of a convex shape.** It is convex in the point, which gives, with plain code and no iteration beyond narrowing in on a minimum: overlap of a sphere or
  capsule with any shape (the segment's minimum distance against the radius), the sweep of a sphere or capsule (step by gap over slope, a lower bound that is exact for convex shapes), the push out of
  a penetration, and rays against spheres and capsules. Boxes against boxes use the separating-axis test; rays against boxes use slabs. Alternative: GJK and EPA for all convex pairs; more general
  (convex meshes later) and more code to get right; not needed for three shapes.
- **A first version of the sweep stepped by the gap** and, after 128 steps, stopped the sphere where it was: a character walking along a wall at a gap of a millimetre was stopped after a tenth of a
  unit. Caught by reasoning before any test ran. The step is now the gap over how much the move points at the shape; a move along or away from a shape never touches it, at any length.
- **Brute force, with a box around each collider as the first test.** Fast enough for the hundreds of colliders of a small game; documented as the place for a grid. No spatial index was built, and
  nothing measured says one is needed.
- **Triggers are passed through by rays, sphere casts and `move`, and found by overlap tests.** Alternative: a flag on each query; rejected as noise: every question about a coin or a zone is an overlap,
  and every question about a wall or a floor is a ray or a move.
- **A character is a sphere or a capsule and `move` slides it** (Quake-style: sweep, stop a millimetre short, remove the part of the motion that goes into the surface, up to four touches; pushed out of
  anything it starts inside). A box cannot be moved: its sweep against a box needs more than this machinery and a game's character is round. The position is changed through the parent, so a character in
  a hierarchy works. `grounded` is a contact normal that points up more than 0.7.
- **Events are once a frame after the entities have run, not once a step**, from the colliders as they are then, as enter, stay and exit for each of the two entities, in two families: trigger
  (one of the two is a trigger) and collision (neither is; it reports overlap, nothing separates them). Pairs where neither entity has an object are skipped, so scenery is free (checked every frame
  otherwise: n squared with n the number of colliders). The list is made first and the hooks run after, so a hook may destroy anything; the destruction happens after all of them (`destroyLater`).
- **The fixed step is `onFixedUpdate`**, with the interval in `ClockConfig` (1/60 s) and at most 8 steps a frame (the rest of the owed time is let go, so a slow game slows down instead of
  spiralling). It exists for what must behave the same at any frame rate, and for rigid bodies later; events do not use it (they would run several times a frame for no reason). Collector's player
  still moves in `onUpdate`.
- **Collector** lost its circles: the player has a sphere, the walls boxes, coins and hazards trigger spheres, in four groups (`Layers.hpp`); the player is moved by `Physics::move` (the arena clamp is gone:
  the walls stop it), and picking up a coin or being hit is `physics.overlaps`. The engine draws the colliders (key 9), so the game only draws the arena's bounds.
- **Not done, on purpose:** rigid bodies, mesh and convex colliders, moving boxes, sweeps of boxes as queries, a spatial index.

## Physics, level 3: rigid bodies (12.7, 2026-11-26)

- **Jolt Physics, v5.3.0, fetched and linked statically like the other dependencies, used only in `RigidBodyWorld.cpp`** (a class with no Jolt type in its header). Alternative: a solver of
  our own; rejected, because stable stacking, friction and resting contact are the hard part and are a library's whole job. Jolt was chosen over Bullet and PhysX for being modern, small to build and MIT.
  It runs with its single-threaded job system, so the "every call from the main thread" rule holds. Its CMake options turn off its samples, tests and viewer, its interprocedural optimisation, floating-point
  traps, and turn on RTTI and exceptions (like the rest of Lens). It adds a few minutes to a clean build.
- **The entities stay the truth.** A body is made for every entity with a `RigidBody` and a `Collider`, from its world pose and scale; the dynamic body's pose is written back to the entity's
  `Transform`. So rays, overlap tests, `move`, the events and the drawing needed no change, and nothing has two copies of where a thing is. Bodies are made, remade and removed by comparing the scene
  with a copy of what each body was made from (settings, collider, scale) before every step. Moving a dynamic entity's `Transform` by hand teleports its body (what was last written is remembered, so
  the simulation's own writes are not mistaken for moves).
- **A dynamic body cannot have a parent.** The simulation produces world poses; a parent that moves would fight it, and there is no good answer. Such a body is not made, with a warning once (and is
  made when the parent is gone). Static and kinematic bodies may have parents.
- **Kinematic bodies shove, and `move` ignores dynamic bodies.** A kinematic body follows its entity and is given the speed it needs to get there, which is what pushes dynamic bodies. `Physics::move`
  sweeps against static colliders only, so the player walks into a crate and its kinematic body shoves it, instead of stopping dead.
- **Fixed step with the rate as a setting, drawn blended.** Settings `physics.stepsPerSecond` (10 to 480, default 60) and `physics.timeScale` (0 to 10). Each frame adds real time times the scale to what is
  owed, runs the whole steps (at most 8: the rest of the debt is let go), and draws every dynamic body at the fraction of the next step the frame is in, between its last two states. That keeps the result
  independent of the framerate and smooth on a fast display, at the cost of drawing up to one step behind. A variable step was not considered: it makes results depend on frame time.
  Order in a frame: each step runs every entity's `onFixedUpdate` and then the simulation; then `onUpdate`; then the touch events (once a frame).
- **Collision groups.** Jolt filters by an object layer of 16 bits; ours are a group and a mask of 32 bits each. Each combination of (group, mask, moves) used gets an object layer number as it appears, and the
  filters look at the table: two bodies meet when each is in a group the other looks at (and at least one moves). Alternative: Jolt's group filter, which needs a subclass of a serializable base class.
- **Failures found while building it.** The temporary memory of a step is a fixed block that Jolt aborts on when it runs out (8 MB was too little for contact buffers sized for 10240 constraints; the limits are
  now 4096 bodies and 16 MB); and Jolt's allocator must be registered before the temporary allocator is made, which is why the library's setup is the first member of the simulation (a reference-counted
  setup, so several engines in one program work). Changing gravity wakes sleeping bodies (otherwise they would ignore it).
- **Collector** has a static floor and walls, a kinematic player, and four dynamic crates that fall in when a round starts and are pushed about.
- **Not done, on purpose:** joints (hinge, fixed, spring: the next step), contact details in events (point, normal, impulse: the events still say that shapes overlap), mesh and convex colliders, and bodies in
  hierarchies that are dynamic.

## Audio (12.6, 2026-11-27)

What was built is in `audio.md`; this is why.

- **miniaudio, hidden inside the library.** One header, public domain (MIT-0), no build of its own (`lens_fetch(... HEADER_ONLY)`); it opens the device on every system, mixes, resamples, positions and
  fades. Its resource manager (and its threads and job queue) is switched off (`MA_NO_RESOURCE_MANAGER`): Lens decodes and keeps its own sounds. Alternatives: OpenAL Soft (a library to ship next to
  Lens, and its 3D model is the older one), FMOD and Wwise (commercial, and not something that builds from a fetch), SoLoud (a smaller community). Frameworks linked on macOS: CoreFoundation, CoreAudio,
  AudioToolbox.
- **Ogg Vorbis through stb_vorbis, as a miniaudio data source.** miniaudio reads WAV, MP3 and FLAC but not Vorbis, and the free sounds that games use are mostly `.ogg` (all of Collector's are). stb_vorbis is
  already in the stb files we fetch; it is built as a small C library (like SPIRV-Reflect), and `SoundFile.cpp` makes it a `ma_data_source` (read, seek, format, length), so a streamed or looping
  Vorbis sound behaves like the others. The format is found out from the first four bytes (`OggS`), not from the name. stb_vorbis is not meant for hostile files; the docs say so.
- **A sound is an asset with the same rules as the others** (handle with a generation, shared by file, named, released, errors through `lastError()`); in memory (decoded whole to floats, at most 128 MB)
  or streamed (a file each voice reads from). Voices hold what they play, so releasing a sound does not cut it off. Decoding everything to float costs memory for long sounds, which is what `stream` is for;
  16-bit storage would halve it and was not worth a second code path.
- **Voices are handles with generations, not objects.** 64 slots; a stale handle is found out. A full house gives up a fading voice, then the quietest non-looping one (volume times the distance gain, which
  is what the listener would hear); loops are never evicted, so a game that starts 64 loops is told so instead of losing one silently.
- **The listener is the active camera**, read once a frame (`setListener` overrides it). Distance is miniaudio's linear model (full up to `minDistance`, silent at `maxDistance`): it is predictable and
  a game can tune it with two numbers; the inverse-distance models of real sound never reach silence, which costs voices. No Doppler (the factor is set to 0): it needs velocities and sounds wrong at game speeds.
- **`AudioSource` is a part, read at the end of each frame**, not a hook: the engine keeps a small memory per entity (its voice and the values it was last set from), starts the part on first sight,
  follows the world matrix, applies changes, and stops when the entity or part is gone (found by looking at what was not seen this frame). A part that ended is not restarted by itself: otherwise a one-shot
  would play again every frame.
- **No device is the normal case for tests, and not an error anywhere.** `AudioOutput::Auto` gives a headless engine none. Without a device the engine mixes and discards a frame's worth of sound each
  frame (at most 0.25 s), so voices end on time and `isPlaying` is true to the sound; the tests also call `render` themselves to read the mixed numbers and check levels, panning and distance.
- **Settings:** `audio.master`, `music`, `effects` (0 to 1) and `muted`, in the settings file; two buses are miniaudio sound groups, the master is the engine's volume. Applied once a frame.
- **Collector** has real sounds, CC0, chosen from Kenney's packs and OpenGameArt (the first plan was to synthesise them; the user asked for downloaded ones). `tools/make_collector_assets.py` rebuilds
  them. Kenney's site answers plain `curl` with 403; the script sends a browser name and the page as referrer, as the page's own "Continue without donating" does. The crates knock (with a pause so that
  a rattling crate is one knock), the coin, the hit and the jingles play on the events of the rules, and the music (streamed, 35% volume) fades in over two seconds. `F7` cycles the master volume.
- **Not done, on purpose:** effects, blocking by walls, Doppler, microphone, a mixer graph, surround and scheduling at a sample (the reasons are in `audio.md`).


## Second audit (2026-11-27)

A second full review (architecture, code quality, SOLID and patterns, simplicity, build and tooling) after the features of phase 12 were added, run as the `audit` skill (`.claude/skills/audit`).
Debug, release and sanitizer builds passed before it (1103 tests) and after (1111). Nothing was pushed. Decisions, with what was left out on purpose:

- **The long loader search found one more bug the short run did not.** The normal sanitizer run was clean; `LENS_FUZZ_ROUNDS=20000` found that the glTF importer loaded a sampler's `wrapS` and `wrapT` as
  C enums (`cgltf_wrap_mode`), which is undefined behaviour for a number that is not a wrap mode. The first audit made the filters read as numbers and missed these two. A unit test with invalid sampler
  numbers fails under the sanitizers without the fix. Lesson kept: when a rule says "a number read from a file into a C enum is read as a number first", search for every such field, not the ones that were hit.
- **`scopeExit` and `onFailure`** (`util/ScopeGuard.hpp`) replaced six `try { ... } catch (...) { undo; throw; }` blocks. `scopeExit` runs always (the texture references a material copies), `onFailure` only
  when an exception leaves the scope (a half-built model, a voice slot, a half-made set of semaphores, a pipeline layout). A cleanup that throws is dropped, so the caller sees the original error. Alternative:
  keep the blocks; rejected, because the same shape was written six times and one of them had the wrong extent (next point).
- **A leak the guard fixed.** A scene file material that loaded its pictures and then failed before `addMaterial` (a bad `alphaMode`) left the textures loaded, because the old block only covered
  `addMaterial`. The guard covers the whole function; a test fails on the old code (five textures instead of four).
- **`DeveloperWindow`.** `DeveloperTools` needed three things of a window (set the title, set the title suffix, the screen density) and took the whole `GlfwWindow`. They are a small interface that
  `GlfwWindow` implements, in `platform/` so that `platform` does not depend on `engine`. The title tests use a fake window, so they run without a display (they used to skip themselves). `Bootstrap`
  still names `GlfwWindow`: it is the one place that makes it.
- **`MeshPipeline`'s constructor** went from 149 to 106 lines: the vertex layout, the blend state and the pipeline layout are functions of their own. Not split further: the rest fills Vulkan structures
  that point at each other's locals, and moving them apart would hide that.
- **Read and left alone:** `AudioImpl.cpp` (a facade over miniaudio; the length is the public `Audio` surface, and a voice pool would still need miniaudio's sounds), `AssetsImpl.cpp` (seven kinds with the
  same add, load, drop, release and find, on top of `AssetPool`; splitting moves the repetition, it does not remove it) and `RigidBodyWorld.cpp` (one wrapper that keeps Jolt's types inside; only its outline was read).
- **Stale text** was fixed: the debug preset's description, the `scripts/` name in the asset generators, and roadmap lines that listed done work (the window mode test, sanitizer builds and fuzzing) as to do.
- **Not done:** the default layer of `mise run test` is still `debug`, which is a preset name; it works, and the change is cosmetic.

## CI removed (2026-11-27)

- **`.github/workflows/ci.yml` is gone.** It built Linux, macOS and Windows and a Linux sanitizer job, but only as `continue-on-error` jobs that were meant to show what was missing; the project is never pushed
  or run on hosted runners, and the checks that matter (debug, release, sanitize and the window tests) run locally from the presets before each commit. The workflow was a file nobody ran.
  Alternative: keep it for the day Windows is picked up; rejected, because it can be written again then, with what is known by then (the MSVC and Vulkan SDK steps were never tested anyway).
- **The earlier entries that name the CI stay as they were** (this is a history). The roadmap, the README, `testing.md` and the guide no longer mention it; Linux and Windows remain unverified.

## Profiling (phase 15, 2026-11-27)

- **An own profiler, not Tracy or another library.** Scoped timers behind the public `Profiler` interface, a history with hitch capture, and a saved run (CSV, Chrome trace, summary JSON). The trace opens in
  Perfetto, so there is no viewer to write, and no third-party type is in the public API. Alternative: link Tracy behind a build switch; kept for later, if the numbers ever need more than this gives.
- **The scopes are names that are string literals, kept by pointer.** Nothing is allocated for a scope, and a steady frame allocates nothing (the lists are reserved once). The price is that a name must outlive the
  engine, which is said in the header.
- **The statistics' totals stay the Scene pass's.** `drawCalls` and `triangles` were what the camera sees; summing every pass would have changed what a number already meant. Each pass has its own row in `passes`.
- **The tool that compares profiles is C++, not Python.** The project's rule is that a tool a test needs is not Python (`tools/README.md`). Its logic is in `internal/engine/profiling/ProfileCompare`, with unit tests.
- **The comparison fails on the average and the median frame time, by more than 10%, and the numbers that justified it were wrong twice.** First measurement: identical runs differ by 19% (600 frames) and
  about 7% (1500), limit 15%. That noise was the engine's, not the machine's: the rigid-body bugs below made every run do different physics work. Second: after the fixes, 2% and 5%, limit 10%, gate on the
  average and the 1% low. Third, and current: those runs were made in a slow state of the machine (on battery, said the player); recorded again in a fast state, the same scene took a third less (2.6 ms a
  frame, not 3.9), the median repeated within 1%, the average within 3% (6% for short runs), and the **1% low did not repeat at all** (5.7 to 8.2 ms, 40% apart: with the spikes down to one frame in a
  hundred, it sits on the edge between normal frames and spikes). So the gate is the average and the median, the limit stays 10%, and the baselines were recorded again.
- **A fourth correction, made the same day: the machine's state is not just the power source.** Measuring the effect of step 16.1 against the new baseline, with the laptop plugged in, the scene took 3.9
  ms again, with the GPU at 2.5 ms against 1.7 ms for the same drawing and the CPU-side numbers unchanged. The explanation "battery against AC" was therefore too simple (the load of the machine, a charging
  battery and heat are other candidates; which one it was is not known). What was done: `lens_profile_compare` now treats the **GPU time as the control** (same draw calls and triangles, very different GPU time
  means a different machine state, and says so; `--strict-setup` makes it an error), and the docs say to compare in one session, alternating the runs, and not to trust a stored baseline across sessions.
  Lessons: before calling a measurement noisy, check that it measures the same thing each time; and keep a number in the measurement that the change cannot affect, so that drift shows.
- **Two bugs the stress scene found in the rigid-body world** (`RigidBodyWorld.cpp`); both made a tumbling body forget its speed, and both come from asking whether something "changed" by an exact or a too fine
  comparison, on numbers that had been through a matrix:
  1. `samePose` compared rotations with `|dot| >= 1 - 1e-8`. In 32-bit floats that is `dot == 1`, so a rotation read back from a matrix (a rounding step off) counted as "moved by somebody", and the body was
     put back at its drawn place and woken, every step.
  2. `reconcile` compared the scale read back from the matrix with the recorded one exactly. For a body that is turned it comes out as 0.99999994 for 1, which counted as "the scale changed", and the body was
     made again, from rest, in the air.
  What the game showed: cubes that hung in the air for a while and then fell, bodies that never went to sleep (167 of 300 awake after minutes, 65 of 80 in the unit test) and some that fell through the floor
  (the speed built up while the body was held in place). Collector never showed it: its crates barely turn, and an unturned body reads back exactly. The tests: a body in free fall that tumbles must keep gaining
  speed, a body drawn between steps simulates exactly like one drawn at the end of them, and a crowd dropped into an arena must settle and sleep. Each fails on the old code. Lesson kept: a "did it change?" test on
  a value that has been through a matrix needs a tolerance larger than float noise, and a test for the code that says "somebody moved it" must tumble the body.

## Phase 16 - performance foundations, step 16.1 (2026-11-27)

- **Compiler flags were decided by measuring, and most did nothing.** Four builds of the release configuration, three runs of two scenes each, one after the other in one session (the GPU time was flat
  across them, 8.37 to 8.41 ms, which is how to tell the machine did not drift). In a scene that is bound by the CPU (50,000 cubes) **link-time optimisation made `Prepare shadows` 18% faster** (1.95 to 1.59 ms)
  and the record stage 5% faster; Jolt's tools off made 1 to 2% (noise). `-mcpu=native` and `-fno-math-errno` added nothing on top of LTO (record stage 8.96 to 8.91 ms), and in a physics scene (3,000 bodies)
  nothing changed anything: the step is Jolt's own code. So: **LTO is on in the release preset** (`LENS_LTO`), Jolt's own profiler, debug renderer and object stream are **off** (`LENS_JOLT_TOOLS`: Lens uses
  none of them, they cost speed even when idle, and the check is free), and the options for `native` and `no-math-errno` were **removed** rather than kept unused. Alternative: keep them as opt-in; rejected,
  because an option nobody can show a gain for is clutter, and `native` makes the library not run on other machines. Worth measuring again `native` once the SIMD kernels of step 16.4 exist.
- **The first flags experiment was wrong, and the reason is a lesson.** Variants recorded one after the other got steadily faster (frame average 6.40, 6.02, 5.64 ms), which looked like a win for each flag.
  The median was identical in all of them and the GPU time (which a CPU-side flag cannot change) had fallen by 20%: the machine was moving to a higher power state during the session. The player had said the
  baselines were recorded on battery (which turned out not to be the whole explanation, see above). The comparison had to be redone in one steady session, with CPU-side numbers only.
- **Allocation counting is a build option with its own preset** (`profile`), not a setting. It replaces `operator new` and `operator delete` in the library (the symbols are hidden, so the game's own
  allocations are not touched) and the physics library's allocator, counts calls and bytes in two relaxed atomics, and the frame loop and every profiler scope read them. A normal build has no replacement
  operators and the functions return 0. Alternatives: a setting (rejected: replacing the operators cannot be switched at run time), the system's malloc statistics (rejected: they give totals, not calls
  per scope), and tracing every allocation with its call stack (rejected for now: the count per scope found the targets without the cost). The sanitizer preset does not count: replacing `operator new`
  under AddressSanitizer would hide mismatches from it.
- **What it found:** the engine allocates 56 to 59 times a frame in the stress scene whatever its size, none of it in the drawing of the scene. The rest is the overlay's text (36), the physics events (10 to 11,
  and the bytes grow with the bodies), the lights (5 to 6) and the swapchain acquire (4). These are the targets of 16.2.
- **The default gate of `lens_profile_compare` is the average and the median frame time.** See the profiling entry above: recorded plugged in, the 1% low differs by 40% between identical runs, the median by 1%.

## Phase 16 - step 16.2: memory and what the profile found (2026-11-27)

- **The per-frame arena was left out, because the measurements did not ask for it.** The plan had one. Every allocation the counter found in a steady frame was "a list that is made again every frame and
  grows by doubling", which a list kept in a member (with `clear()` and its room kept) fixes without a new kind of allocator: the physics events, the lights, the GPU timings, the see-through objects, the
  fonts of the canvas, the statistics' sort. An arena with no user would be speculative; it comes back when instancing (phase 17) needs lists whose size changes from frame to frame.
- **The biggest finding was not memory: the physics events were O(n squared).** `PhysicsImpl::updateEvents` tested every pair of colliders, then threw away the pairs where neither entity had an object (a
  script to tell): 4.5 million pairs for 3,000 bodies, 2.96 ms a frame. Now only pairs with an object are looked at (each entity that has an object against every collider), so rigid bodies that nothing
  listens to cost a gather and nothing more: **2.96 to 0.14 ms (-95%)**, and the frame of that scene 13.5 to 10.6 ms. The two maps became sorted vectors (the order of the events is the same: scripts can see it).
  Not done and worth doing: the queries (`raycast`, `overlap`...) still gather every collider and test it, for every call; that is the cost a benchmark of thousands of queries a frame would find.
- **The second finding was a hot spot: `Transform::matrix()`.** A CPU sample of 50,000 cubes showed the driver (MoltenVK and Metal) as most of the busy time, and `worldMatrixOf` and `Mat4::operator*` as
  the top two functions of Lens's own code. `matrix()` made three matrices and multiplied them twice; it is now the rotation's columns scaled, with the position as the last column, the same numbers
  (a test compares 500 random transforms exactly) for a quarter of the work. **Prepare shadows 1.59 to 0.85 ms (-46%), Record scene 4.71 to 3.84 ms (-18%), the record stage 8.96 to 7.32 ms (-18%),
  the frame -6%**, with the GPU time unchanged (-0.3%) in four alternating runs. A cache of world matrices with dirty flags was **not built**: games write `Transform&` directly, so nothing can tell
  when one changed, and the direct formula took most of the cost anyway.
- **Method:** the commit before the step was built in a second worktree with the same configuration, and runs of the two were alternated in one session, judged on CPU-side scopes with the GPU time as the
  control (flat). The "Physics step -20%" in one table was a trap: the simulation runs in real time, so a faster frame owes fewer steps per frame; it is not a faster step.
- **Not done, left as it is:** the developer overlay's own allocations (a developer tool), and the one allocation per physics step in Jolt. In a scene of 100,000 cubes the CPU time is mostly the driver's
  (push constants, binding, encoding one draw at a time), which only fewer draws will reduce: that is phase 17.

## Phase 16 - step 16.3: threads for the physics (2026-11-27)

- **Jolt's own thread pool, not a pool of ours.** The simulation's jobs run on `JPH::JobSystemThreadPool`, owned by the physics world and sized by `performance.threads`. Jolt's header calls it an example
  implementation, but it is what the library is built and tested with, and a pool of ours would have had to implement Jolt's barriers for no gain. **The engine's own general pool (a `parallelFor`) was not
  built in this step**, and nor was the SIMD layer (16.4): neither had a user yet, and the arena (16.2) taught the cost of building the tool before its user. Both come with frustum culling (phase 17),
  where they are measured on a real loop. This shrinks phase 16 to three steps.
- **The setting is `performance.threads`, and 1 means "no workers".** The plan said `workerThreads`; with that name "1" would be "one worker", and a way to say none is needed (debugging, exact repeatability).
  `threads` counts the engine's own thread, which also runs jobs while it waits. 0 is the engine's choice, 1 is no workers, up to 64, and never more than the machine has. It changes while the game runs.
- **What "automatic" means was decided by measuring, not by the core count.** On a 10 fast + 4 slow cores machine the step was 4.0x faster with 10 threads and 3.3x with 14 (the sweep in `docs/profiling.md`): the
  fast cores wait for the slow ones at the end of every step. So automatic is the number of fast cores where the system says (`hw.perflevel0.physicalcpu` on macOS), and all hardware threads elsewhere (not
  verified there: Linux and Windows have never been built).
- **The results do not depend on the thread count, and this is tested, not assumed.** The same crowd simulated with 1, 2 and 8 threads, and with the count changed in the middle of the run, ends with the same
  position, rotation and velocity for every body, bit for bit. Jolt promises it; the test makes the engine's use of it keep the promise. A run for a benchmark can therefore use any thread count.
- **The rule that makes it safe:** no listener is registered with Jolt, so a worker never calls into Lens, let alone into the game's code. The step returns only when its jobs are done, and the engine's thread
  copies the places in before it and out after it. `docs/threading.md` says so as the contract for every later use of workers.
- **ThreadSanitizer came with it** (the `tsan` preset, moved up from 16.5): the whole suite passes under it, and it was checked to catch a deliberate race built with the same flags. It cannot be combined with
  AddressSanitizer, so it is a preset of its own.
- **The result:** the physics step 3.3 to 3.4 times faster with 4 or more threads; the frame of the maximum scene (100,000 cubes, 4,000 bodies) 97.8 to 55.0 ms. What is left in that frame is the driver's
  submission of 104,000 draws and the engine's recording of them (phase 17).
- **A trap worth keeping:** a comparison of "physics time per frame" between thread counts is not a comparison of the physics: faster frames owe fewer steps. The step is the unit.

## Phase 17 - step 17.1: frustum culling (2026-11-27)

- **Conservative on purpose.** `Frustum::intersects` says no only when a box is certainly outside the six planes; a box that is outside near a corner may be kept (drawn for nothing), and a box with a number that
  is not a number is kept (drawn as it was before). A test that decides what is *not* drawn is judged by what it wrongly leaves out, so that is what the tests measure, not how much it removes.
- **The shadow casters are culled by where their shadow falls, not by where they are.** A caster outside the view can still shadow something in it. A shadow falls along the sun's light, so on the plane
  across the light a caster matters only if its box overlaps the view's (widened by the margin the shader's 3 by 3 filter and its normal offset can reach: 3 map pixels plus the offset). The map is still
  fitted around all the casters, so what it holds where it is looked at does not change; changing the fit would have changed the pictures, and the better answer to a map spread over far casters is the
  cascades of phase 19.
- **A bug the test found in my first version:** for a view whose corners are not numbers (a matrix that cannot be inverted) the culling dropped *everything*: `std::min` and `std::max` skip a NaN, and what
  was left looked like a view that sees nothing. The corners are now checked first. A test I had written for this case did not test it (`Mat4{}` is the identity, not zeros), which is how it was found.
- **Not built, because the profile did not ask for it:** the engine's own thread pool and the SIMD layer. The culling loop costs less than it saves (the CPU time of recording went down), so there is nothing
  yet to parallelize. They remain deferred to a step where a measured loop needs them.
- **The result is smaller than the plan hoped** (100,000 draw calls to 67,594, the frame 14% faster), because the stress camera sees about half the field. A scene with more to hide gains more; the rest of
  the frame is the driver's per-draw cost, which instancing (17.2) is for.
- **Findings for 17.3 (capacity):** the descriptor pool holds 256 sets for all bind groups, so the engine supports about 240 materials and the 241st fails with `vkAllocateDescriptorSets failed`, an error
  that does not say why (found by a test of mine that made 400 materials). The physics queries still gather every collider for every call. Both are limits a scene of thousands of objects or queries meets.

## Phase 17 - step 17.2: GPU instancing (2026-11-27)

- **One shader path, not two.** The model matrix is per-instance vertex data (binding 1, input rate instance, as four `vec4` at locations 4 to 7: four vec4 and not a mat4 so that the interface check, which
  compares one component set per location, stays simple). With `graphics.instancing` off a draw has one instance. Two shaders (push constant and instanced) would have doubled what is tested and let them drift apart.
- **Grouping is by mesh and material, with a stamped hash (`GroupIndex`)** that is cleared by incrementing a stamp, so a frame allocates nothing once the lists have their room. Blended objects are not grouped
  (order matters for them); they are sorted farthest first and drawn after the sky, as before.
- **The shadow pass puts the sun's matrix times the model in the instance data, computed on the CPU in float** exactly as the shader did, so the depths are identical and the pictures with shadows stay
  identical (tested on a real GPU, on and off, Medium and High).
- **The instance buffers are CPU-writable vertex buffers, one per frame in flight**, replaced by a bigger one (doubling) when a frame needs more. That is memory in a mapped buffer written every frame, 64 bytes an
  instance: 6.4 MB for 100,000 objects, twice (two frames). A GPU-side matrix buffer that is updated only for what moved is a later idea, when a scene is mostly still.
- **Test changes this forced:** the null-device test world turns instancing off, because most older tests count draws per object; tests of the instanced path assert the groups. The test that checks memory
  with and without shadows now draws once with shadows first, because the shadow pass keeps its small instance buffers.
- **A mistake caught late:** a designated initializer out of the declaration's order compiled in debug and failed the release and profile builds (`-Werror`): another reason all presets run before a commit.
- **Result:** 100,000 cubes, 67,594 draw calls to 8, frame 45.3 to 9.5 ms (4.8x); 1,000 cubes unchanged. See "Instancing" in `docs/profiling.md`.

## Phase 17 - step 17.3: capacity, the first part (2026-11-27)

- **The descriptor pool grows and takes its sets back.** It held 256 sets for the whole device, so the 241st material failed with an error that did not say why; and it never gave a set back, so a
  material that was released (or a frame's bind groups made again when a setting changed) used its set for good. The pool is now a list: a pool of 1024 sets (room for the biggest group, a material with one
  uniform buffer and five textures), a new pool when the last is full, and a bind group frees its set when it goes (`VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT`). Freeing is safe because assets are
  retired for the frames in flight before they are destroyed, and the frame's own groups are made again only after the GPU is idle. A bind group whose creation throws gives its set back too (a constructor
  that throws never runs its destructor). A test makes 3,000 materials twice on a real GPU.
- **`physics.maxBodies`** (4096 by default, 16 to 50,000) is a setting. Jolt needs the number when the system is made, so changing it makes the system again and the bodies are made again at the next
  step from their entities: their speeds are lost, and the setting says so. The pairs and contacts scale with it, **and I made them bigger than before** (8 and 4 times the bodies; they were 2 and 1): at
  8,000 bodies falling into a small arena the old ratios made Jolt report an error in every step, because a pile of boxes touches more than one thing each. The memory a step works in is 4 KB a body.
- **Physics queries no longer make a list of every collider.** A query visits the colliders in the layers it asks for and builds the shape of those only, with nothing allocated: 600 queries over 10,000
  colliders went from 156 ms to 20 ms (7.8x, release build, one thread). It is still a loop over the colliders of the layer, so a query still costs more the more of them there are; a spatial structure is
  the next step if a game needs it, and none does yet.
- **The stress scene moved by the frame number, so its speed depended on the framerate.** The lights, the cubes that turn and the camera used `frame * 1/60`: at 300 frames a second they went five times
  slower than at 60. They now use the clock (`engine.time()`), so the scene moves at the same speed whatever the framerate. The physics itself was already independent (fixed steps taken from the time that
  passed, at most 8 a frame, with the rest let go when a game cannot keep up: a game that falls behind slows down). One consequence for a comparison of two runs: they no longer see exactly the same
  camera positions, since a faster build is further along its path after the same number of frames; over the 90 frames of a profile that is a few degrees of the orbit.
- **Not done in this step:** point lights beyond 16 (clustered or tiled shading). It is a change of the shader and of the light data, large enough to be decided on its own.
- **Jolt is optimised in the debug build** (`-O2` on its target only; its checks stay on): 2,000 bodies cost 148 ms a step without it and 8.9 ms with it. It is still far slower than release at thousands of bodies,
  so the many-body scenes are for the release build.
- **The stress bodies start in layers over the arena** (a grid of slots, 1.4 m apart in each direction, a little off their slots) and no longer at random heights up to 1,000 m: they fall together, land and
  pile up within seconds, so a long profile from frame 0 shows the fall, the landing and the pile (release, 8,000 bodies: 1.9, 2.9 and 5.8 ms a step). The random heights meant that most of a short profile
  measured bodies still falling.

## Phase 18 - the order changed, and the first GPU gain (2026-11-27)

- **Parallel recording (18.1) is postponed, on the profile's word.** At 100,000 cubes the CPU's recording work (3.8 ms) is behind a GPU that takes 5.0 ms: the frame waits for the GPU for 5.2 ms. Faster
  recording would only wait longer. It comes back when a scene is bound by the CPU (many different meshes and materials, which instancing cannot merge). The order is now: the GPU first (18.3), then the
  background loading of assets (18.2).
- **The GPU's passes were looked at before choosing what to build.** The Scene pass took 85% of the GPU, and of it the lights took 2.7 of 4.3 ms: the loop did the whole lighting for every light for every
  pixel. A one-line skip of the lights that do not reach the pixel took the Scene pass from 4.3 to 2.1 ms. Compressed textures, quantised vertices and the other 18.3 items are about memory and bandwidth,
  and nothing measured says this scene is limited by either; they wait for a scene or a measurement that asks for them.
- **Light loops are still the biggest cost and a clustered or tiled light list would be the next step** (it is also what more than 16 lights need): with 1 light the Scene pass is 1.6 ms, with 16 it is
  2.1 ms now, so about 0.5 ms for the 16 lights remains.

## Phase 18 - step 18.2: loading in the background (2026-11-27)

- **A request object, not a handle that is not ready.** `loadModelAsync` returns a `LoadHandle`; `loadState` says Pending, Ready or Failed; `takeModel` gives the asset (and its reference) once it is Ready.
  The model handle only exists when the model is whole, so nothing can place half a model in a scene, and every use of a handle stays as it was. Textures, models and environments were done; fonts and sounds
  were not (small, or streamed already).
- **Two halves, and only the first runs on a worker.** Reading and decoding (`loadImage`, `loadHdrImage`, and the new `prepareGltf`, which parses the file, reads every mesh and decodes every picture
  without making anything) touch no engine state; making the asset (`commitGltf`, `addTexture`, ...) is the engine's thread, in the frame, a budget of 2 ms (at least one request a frame). The glTF importer had
  mixed the two (it uploaded as it read), so it was split: `importGltf` is now `prepareGltf` then `commitGltf`, which is what keeps every existing test of it honest. Its order of meshes and materials in
  a model is now the order of first use, where it was the order of a map of pointers.
- **One thread count.** `performance.threads` gives the physics `n` threads and the loads `n - 1` workers; with 1 there are none and `update` does the decoding itself, a job a frame within the budget.
  The same results either way (a test loads the same model both ways and compares the pictures on a GPU, pixel for pixel).
- **What it costs and gains:** a 4096 by 4096 picture stalls a frame for 37 ms with `loadTexture` and takes 0.1 ms in the frame of `loadTextureAsync` (decoding only: the null device has no upload). **Not measured:**
  the upload of a big picture on a real GPU, which still happens in one frame; a model is made in one piece too, so a huge one can use more than the budget in a frame. Splitting a model's making over
  frames would be the next step if that shows up.
- **What a worker must not do** is in `docs/threading.md`. The robustness test of the loaders now also loads damaged files through the background path, on two workers.

## Phase 17 - step 17.3 completed: 128 point lights (2026-11-27)

- **Tiles, not clusters, and made on the CPU.** The picture is cut in 16 by 9 tiles; a tile lists up to 32 lights by number (a byte each, 255 ends a short list). A light's sphere is put in the tiles that the
  projection of the box around it covers: more than the sphere, never less. A light that reaches the camera is in every tile, and one behind it in none. No depth is used (a tile is a column of the view), which a
  cluster grid would add; the cost of that shows only when many lights are at very different depths on the same pixels. The rejected options: a compute pass (the rhi has no compute yet) and storage buffers (it has
  uniform buffers and textures only), so the lists fit in the frame's uniform block: 128 lights (4 KB) and the lists (4.6 KB) make 9.2 KB, under the 16 KB every GPU must allow.
- **A tile that more than 32 lights reach keeps the 32 nearest to the camera** (the lights are put in nearest first). That is a limit, said in the setting's description, and a GPU test stays under it.
- **`graphics.lightCulling`** is the off switch for comparing, like culling and instancing: off, every tile lists the 32 nearest lights. My first test of the picture compared the sum of one lamp at a time with
  all of them: it passed with the tiles broken on purpose, because both sides used the same tiles. The comparison with the switch off is the one that fails when the rectangles are too small.
- **Result:** the Scene pass at 100,000 cubes is 1.5 ms with 16, 64 or 128 lights; every pixel checking every light takes 2.7 to 3.9 ms. See "Many lights" in `docs/profiling.md`.

## Phase 19 - step 19.1: cascaded shadow maps (2026-11-27)

- **An atlas, not a texture array.** The rendering interface has no array textures, and a depth atlas of 2 by 2 tiles needs only one new call (`CommandList::setViewport`, which also sets the scissor): each
  cascade is drawn into its tile, and the shader reads the tile. With one cascade the tile is the whole map. A tile is half the map across, so 3 or 4 cascades have a quarter of the pixels each; the
  memory does not change with the number of cascades.
- **The slice's sphere, not its box.** A box fitted to the slice's corners in the sun's view changes size when the camera turns, and the shadows shimmer; the sphere around the slice does not. It costs
  some pixels (a sphere holds more than the slice) and buys steady edges. The sun's view is moved by whole pixels, as before.
- **The depth range holds the casters toward the sun** that the slice's culling kept: a tower above the view still shadows it. Casters behind the slice, away from the sun, do not widen the range.
- **A mistake the picture showed me.** I gave the shader the size of a pixel of the tile instead of a pixel of the map, so the 3 by 3 filter stepped over two pixels each time and a striped pattern of
  self-shadowing covered the faces of the cubes. Every test of shadows passed (they count pixels that changed, and stripes are pixels that changed); I found it by writing the picture to a file and looking
  at it. A test of the pictures of shadows should compare against something that would be different if the filter were wrong; the one that did is the comparison of culling on and off, which passed too,
  since both sides had the stripes. The number is now made where it can be tested (`ShadowCascade::uvTexel`, checked to be a pixel of the map for any number of cascades).
- **Slices overlap by a tenth** so the shader can blend between cascades where they meet: the next slice starts where the blend of this one begins.
- **What it left as it was:** the filter (3 by 3, no slope-scaled bias), and a shadow that crosses from one cascade to the next is blended, not continuous (the cascades have different pixel sizes).
- **Settings:** `graphics.shadowCascades` (1 to 4, 3) and `graphics.shadowDistance` (100 metres). The tests that count draws per object use one cascade (`NullWorld`), where a caster is one draw.


- **Soft shadows (PCSS), asked for while the cascades were fresh.** The sun's size in degrees is the setting, because that is what physically makes the edge width (the width is the distance between the
  blocker and the receiver times the tangent of half the angle). Sixteen points to search for blockers and sixteen to filter, a Poisson disc turned per pixel by interleaved gradient noise: fine grain instead
  of the banding of fewer regular taps. Capped at 12 pixels of the map, and at least a pixel and a half to look and a pixel to blur, so that no edge is a staircase, even with softness 0.
- **Not done:** the blur is a disc of a fixed number of points, so a very wide penumbra (a high thing, a big sun) shows the grain; more points, or a cheaper blur of the shadow in screen space, would be the next
  step. The blur is capped at 12 pixels of the map, so a high thing with a big sun has a shadow edge that is softer in the world for a coarser cascade (the pixel is bigger there): the far cascades blur
  more metres. Contact hardening is physically right and is what the picture shows (a cube on the floor has a sharp foot).
- **The measurement that did not work:** the GPU ran the scene without shadows more slowly than with them, which is the clock of the GPU following the load. The cost of softness is shown by the three
  softnesses taking the same time, and not by comparing with no shadows.

## Phase 19 - step 19.2: bloom (2026-11-27)

- **The way down and up, in small images of their own**, not a mip chain of one texture: the rendering interface draws into whole render textures and into the faces and levels of cubes, and bloom needs
  neither. About two passes for each level, but each is tiny. The way up writes a second chain (down plus the upsampled smaller one) because the interface has no additive blending: a pass that reads two
  images and writes one needs no blend mode.
- **Added in the tone mapping, not drawn onto the scene image.** The scene image is anti-aliased (several samples a pixel); adding into it would need to be done per sample. The tone mapping reads the scene
  and the glow, adds `glow * intensity` and goes on: the same pass, two reads. With bloom off the glow is bound to the scene image itself and multiplied by 0, so the pass has no black image to keep, and a
  second bind group is the only cost of switching on.
- **Lazy.** The bloom pass and its images are made the first time it is on (and again when the scene image is made again, if it is on): a game that never turns it on has none of it. A test counts the
  null device's pipelines, layouts and textures for a renderer that never uses bloom.
- **What the tests could not tell me:** the first GPU test of a halo passed at once, and I wrote the picture to a file before believing it: a warm halo around the lamp, as it should be.
- **Off by default**: it changes the look of every game. Collector has no key for it yet.

## Phase 19 - step 19.3: particles (2026-11-27)

- **On the CPU, as planned, drawn instanced.** The rendering interface has no compute and no storage buffers, so a GPU simulation would be a new backend feature; a CPU loop over a flat array did 500,000
  particles in 0.6 ms. The draw needed two small interface additions: additive blending and `drawInstanced` (no index buffer, instance data from a vertex buffer).
- **Made at a random moment of the frame**, with the age and the place that moment gives, so a long frame is a line of dots and not a clump; a `duration` that ends mid-frame emits only the part that is left; a
  frame counts for at most a tenth of a second. The owed share of a particle is a double: a rate of 100 over frames of a tenth gave 99 with floats, and a test said so.
- **A part of the scene like the others** (`ComponentKind::ParticleEmitter`, scene file key `particleEmitter`, checked values with messages that name the key). The system keeps the particles in its own map by entity, in order, so the draws always come in the same order; an emitter whose entity or part is gone is dropped.
- **A bug the null-device test found at once:** the pass bound the frame's group before setting a pipeline. The Vulkan backend would have accepted it only by luck.
- **Seen, not only counted:** I wrote a frame to a file: a flame, bright at the base and fading up.
- **Left out:** lit or shadowed particles, soft particles (fading near surfaces, which needs the depth image: with SSAO/SSR), collisions, textures and flipbooks, and a stress knob for the speed of the particles. Collector has no emitters.

## Phase 19 - step 19.4: ambient occlusion (2026-11-27)

- **Why a pass of its own for the depth.** The scene image is anti-aliased and so is its depth; reading a multisampled depth needs a texture type the rendering interface does not have, and resolving it needs a
  step it does not have either. A one-sample image of normals and depth, drawn from the same grouped instances the scene uses, was the smallest thing that needed neither. The price is the opaque things drawn
  twice (the vertex work and a very cheap fragment shader): 0.2 ms at 20,000 cubes, measured later with the reflections on their own. I had written that this was most of the 1.2 to 1.4 ms; the two full-screen passes are.
- **Applied to the ambient light in the scene shader, not to the picture afterwards.** That needed a fifth binding in the frame's group (a white pixel when it is off, so a game that does not use it has no extra
  pass and an unchanged picture) and a second, smaller group over the uniforms alone for the depth pass: the frame's own group holds the image the pass is making.
- **`ScenePass::prepare` split out of `record`** (`record` calls it when it was not done, so every existing user and test is unchanged); the instance data of the frame is written once and drawn by both.
- **Things the pictures showed me:** a fine pattern across the floor was a blur that sampled between pixels (a nearest sampler picks one at a boundary): the offsets are now whole pixels; and far floor at a
  slant darkened by a level or two because its bias did not grow with distance (now 0.02 + 1% of the depth). A test for each: the far corner within one level, and a bare floor within one level.
- **A bug the tests caught in my own tests:** a test that made the pass throw left a rendering pass open and `endFrame` threw instead; the pass now checks what it needs before it begins anything.
- **Limits, said in the setting's text:** glass and cut-outs (alpha mode Mask) are left out of the depth; no temporal filtering; the radius is in metres.

## Phase 19 - step 19.5: reflections in screen space (2026-11-27)

- **The depth image grew a channel, by packing the normal.** It was a normal in three channels and the distance; the reflections need how much the surface reflects. The normal is now two numbers (octahedral
  encoding, in a shared include with the decode, which the ambient occlusion shader uses too) and the third is the reflectivity. No second target was needed (the rendering interface has one colour target a pass).
- **Reflectivity is one number for a material, pushed with each group's draw**, because the depth pass binds no material (its pipeline has no set 1). A texture of roughness or metal is not read. The simplest thing that
  gives "metals and smooth things reflect, rough plain things do not"; a per-pixel version would need the material's textures in the depth pass.
- **The tone mapping reads a third image.** Its bind groups are now made on demand for each choice of what is added (glow, reflections), and dropped when an input changes; an input that is not added is bound to
  the scene image and multiplied by 0, as the glow already was. This also removed a group that was made for nothing at the start (the renderer's count of groups at creation went from 7 to 6).
- **The ambient occlusion's pass (`AoPass`) is now also the depth pass of the reflections** (it records only the depth image when occlusion is off). The name is now narrower than the job; a rename (a depth and
  normals pass) is a small step I did not take in the middle of this one.
- **Pictures first, tests after, and the tests were wrong more than the shader:** the cube is pink, not red (a light of 3 is clipped, and green rises in sRGB as it brightens), so "red minus green" shrank as the
  reflection got stronger; and "a shorter ray reaches less" is false when the weight of a hit falls with the distance. Both tests were replaced by what is true (the red channel; strength; zero; the same picture
  for a plain floor).
- **Left out:** roughness blur, off-screen reflections, per-pixel material, temporal filtering. Collector has no keys for any of the Phase 19 settings yet.

## Phase 19 - step 19.6: depth of field (2026-11-27)

- **A gather, from the depth image, into an image of its own.** The tone mapping got a fourth way to be fed (the sharp scene or the blurred one, with or without the glow, with or without the reflections): its bind
  groups are now made on demand for each of the eight choices, and an input that is not used is bound to the scene image and multiplied by 0, as before. The blur is applied before the glow and the reflections
  are added, which is why they are not blurred: blurring the sum would have needed the reflections and the glow before the tone mapping, in an image of their own.
- **A model of a lens, not a lens.** The radius is `height / (20 * f-number) * |d - focus| / d`: it is 0 at the focus, grows with the distance from it as a share of the distance, and a wide opening blurs
  more. The real circle of confusion also depends on the focal length and the sensor, which a game does not set; the limit in pixels is the setting that matters in practice.
- **The settings the test could not tell me:** my first test counted pixels on an edge between "dark" and "bright", and the background was not dark (a sky colour of 40 of 255). I wrote the picture to a file to see it,
  fixed the thresholds, and found that the cube faces were at 3 and 21 metres and not at 4 and 24 (the cube is 2 metres deep): the test had focused on the wrong distances. In-focus cubes are not exactly as
  sharp as with no blur either (a cube's side faces are at other distances than its front), so the test compares the same cube in and out of focus.
- **Left out:** bokeh, a sharp outline for a blurred foreground, and a focus that follows a thing (a game sets `dofFocusDistance` itself).

## Phase 19 - step 19.7: fog (2026-11-27)

- **Content, not a setting.** Fog is a property of a scene like its ambient light (`Scene::setFog`, `"fog"` in a scene file), because two scenes of one game want different fog and a player's graphics menu
  should not turn it off. A graphics-quality switch for it would have been wrong in the other direction.
- **In the mesh shader, per pixel, by the distance from the camera.** A post-process from the depth image would also fog glass wrongly (glass is not in the depth) and would need the depth pass for a game that
  uses nothing else. `exp(-x^2)` and not `exp(-x)`: it keeps what is near clear and falls fast, which is how fog looks. The height falloff is evaluated at one place, the middle of the way, not integrated along
  it (the exact form has an integral that costs more than the effect shows).
- **The sky is not fogged, and a note in the type says to match the fog to the horizon.** Fogging an environment cube would need its own pass; a game that wants the horizon to disappear sets the fog colour to it.
- **A wrong premise in my test:** I expected a height falloff to change nothing for cubes "at the height of the camera", but the far cubes are 13 metres tall, so the middle of the way to their tops is high. The test
  now checks what is true (a falloff takes less colour out, and some still).
- **Left out:** a fogged sky, volumetric light (god rays), and fog colour from the sun's direction.

## Phase 19 - step 19.8: colour grading and vignette (2026-11-27)

- **After the curve, in the tone mapping pass.** Graded before the curve, a contrast would push light into the shoulder of the curve and a saturation would be undone by it; after it, the numbers mean what
  a screen shows. The pass already reads the scene, so the cost is its multiplications and 32 bytes of push constants.
- **Neutral is skipped, not computed.** `pow(x, 1.0)` and a mix by 1 are not bit-exact on every GPU, so a neutral grade that went through them could change a picture: each operation has its own branch on its neutral
  number (a uniform branch, free), and the settings' defaults are the neutral numbers.
- **A C++ twin of the shader** (as the tone curves have), so the arithmetic is tested with numbers and the shader against it; a simpler vignette formula would have been easier to test and not what looks right: the
  smoothstep from a radius is.
- **A test of mine that proved nothing:** "the neutral look is the picture without any" compared two neutral renders. It now says what it checks (each setting changes the picture; a radius with no strength changes
  nothing), and the bit-for-bit claim is carried by the skipped branches and the comparison with the C++.
- **Left out:** lookup tables, tinted shadows and highlights, per-channel curves.

## Phase 19 - step 19.9: spot lights (2026-11-27)

- **A point light with a cone, in the same list.** Two lists (points and spots) would have doubled the tiles, the uniform block and the shader loop; one list with a `spot.w` of -2 for "no cone" kept all three. The
  light grew from 32 to 48 bytes because a direction and two angles do not fit in the spare float of the other two vec4s; the frame's uniforms are 11.6 KB, still under the 16 KB minimum.
- **The direction is the entity's forward, like a camera's.** A spot light needs no direction field: turn the entity. The cosines of the angles are made on the CPU (and the inner one is kept a little under the
  outer, so the fade has a width and the shader never divides by nothing, whatever the game wrote).
- **Tiles use the sphere of the light, not its cone.** A cone's bound in the picture (a projected cone) is more code and more ways to be wrong; the sphere is never too small, and the tests that compare the tiles on and
  off with spot lights say the picture is the same. A tighter bound is a saving, not a fix.
- **I misread the stale numbers in my own docs:** the scene guide still said "at most 16 are drawn" from before the tiles; it now says 128 for both kinds.
- **Not done:** shadows from spot lights (the cascaded map is the sun's; a spot would need a map of its own, and each costs a pass), and cookies.

## Phase 19 - step 19.10: light probes (2026-11-27)

- **Ambient cube, not spherical harmonics.** The roadmap said SH. Six colours a probe (one per axis direction, weighted by the normal squared) are simpler to bake and to read in the shader, cannot ring or go negative,
  and for diffuse light look much the same. Six RGBE texels a probe in an `Rgba8Unorm` texture (nearest sampling; the shader blends the eight probes itself, so a probe's light never leaks through linear filtering
  between cells and faces).
- **Baked on the CPU, by a nested renderer, on request.** There is no compute and no 3D texture in the rendering interface, so a probe is six renders (64 by 64, exposure -4 stops so bright lights do not clip in the 8-bit readback,
  decoded times 16) projected with cosine and solid-angle weights (`accumulateProbeFace`). Directions that show only the background take the scene's ambient colour. Bounces (1 to 3) re-bake with the previous probes lit.
- **The baked light replaces the sky and ambient inside the box** (the shader subtracts what it would have added and adds the probes), blended out one cell beyond the edge. Only the first baked volume is used: more would mean
  more textures per frame and a rule for overlaps, which nothing asks for yet.
- **A bug that was not a bug, and one that was.** The second-bounce test failed because the floor it looked at has its normal up and reads the *up* face, which sees nothing the second bounce adds; a block whose side faces the floor
  shows it. The real bug found on the way: the renderer rebound the probe texture only when the pointer changed, and a re-baked texture can take the old one's address, so frames kept the old data. Each baked texture now has a generation.
- **Not done:** several volumes at once, probes that update while playing (a bake blocks for a second), occlusion of probes by walls (a probe in a wall leaks light into the next room), and specular from probes (reflections still come from the sky and the screen).

## Phase 19 - step 19.11: temporal anti-aliasing (2026-11-27)

- **The camera is followed, not the objects.** A velocity for each object needs last frame's matrix for every instance, which the instanced draw (one buffer of matrices a frame) does not keep, and a second colour
  target in the scene pass (one target a pass in the rendering interface). The depth image already says where each pixel is, so the camera's move gives where it was. A moving object is held by the colour range of
  its 3 by 3 neighbourhood: the cost is a faint trail at fast edges. Motion blur (19.12) will use the same reprojection, so it blurs by the camera, not by objects, until per-object velocity is worth its cost.
- **A copy pass for the history, not a swapped pair.** Everything after the scene (depth of field, reflections, glow, tone mapping) reads one image; swapping two images each frame would rebind all their groups each
  frame. A full-screen copy is 0.18 ms for both passes together at 1280 by 720.
- **The shift is in the projection matrix** (`jitteredProjection`), so no shader changed. The light tiles, the culling and the reprojection use the matrix without the shift. The first frame of a renderer has no shift (it has
  nothing to blend with), so a one-frame picture is the same with or without the setting.
- **Screenshots draw a whole sequence.** `renderToImage` makes a renderer for the one picture; with TAA it draws eight frames (a full sequence of shifts), so a screenshot is the settled picture and not one frame.
- **What the tests could not tell.** A shader that reads the history at the same pixel (reprojection removed) passes every picture test, because the colour range pulls any wrong history to within a pixel of the
  right colour: that is what the range is for. The reprojection is tested as a matrix, and checked once on the GPU with a shader that shows the offset.

## Phase 19 - step 19.12: motion blur (2026-11-27)

- **The same camera-only reprojection as the temporal anti-aliasing**, so it blurs a camera's movement and not an object's (see 19.11 for why there is no velocity for each object). The line is centred on the pixel,
  with a share of the frame's movement (`motionBlurStrength`) and a cap of 24 pixels, both so a cut of the camera does not smear the whole picture.
- **Where it sits.** After the depth of field (it reads that image when it is on), before the reflections and the glow, which the tone mapping still adds: the blurred picture is what the tone mapping reads whichever
  of the two made it. The renderer's "where the camera was" moved out of the anti-aliasing so either setting keeps it.
- **A frame of a stale picture was caught by thinking, not by a test:** turning motion blur off while depth of field stayed on would have left the tone mapping on the blur's image for one frame, so the reset runs before the depth of field prepares itself.
- **Not measured under motion:** the stress camera hardly moves, and the pass takes the early exit there.

## Phase 19 - step 19.12b: velocity for every object, and particles after the temporal anti-aliasing (2026-11-27)

The user asked for both "the proper way", after 19.11 and 19.12 followed only the camera. What it took, in the order it was needed:

- **The rendering interface learned to write several images in one pass** (`RenderTextureDesc::extraColorFormats`, `PipelineDesc::extraColorFormats`, `BindGroupEntry::attachment`, `Format::Rg16Float`), where it had one
  colour image a pass. The alternatives were a second geometry pass for the velocity (simpler, but it draws everything again), or packing the velocity into the depth image's channels (no room: normal, reflectivity and
  distance fill the four; and hacky). One pass with two outputs is what production engines do. At most three extras, one sample, no cube: what is needed, and each limit is an error that says so. Both backends, with
  tests that need no GPU (the null backend checks the formats against the pipeline's and the reads before drawing) and tests that do.
- **`RenderingDesc::keepColor`**: a pass that draws over what a render texture has instead of clearing it. The particles needed it, and the null backend refuses it where it cannot work (a frame's own image,
  several samples, a texture never drawn into).
- **`Device::readRenderTexture`**: reads an image back, for tests and tools. The velocity could not be tested without it (the picture tests cannot tell right from wrong, see 19.11), and now it is tested against what
  the matrices give, to a fifth of a percent.
- **`DepthPass` split from `AoPass`.** The pass that made the depth image had become the pass that makes the velocity too, and five features read it; the ambient occlusion is two more passes that read it. Now
  `DepthPass` owns the image and `AoPass` reads it, and each has its own tests.
- **Velocity from the matrix each entity had** (`ScenePass::previousModels_`, by the entity's number, stamped with the frame number so that a thing that was not drawn last frame has none, instead of a velocity from
  several frames ago). The instance data of the depth pass is the matrix and the old one, 128 bytes, in a buffer of its own: the scene pass keeps its 64.
- **Velocity only when asked for**: the first version wrote it whenever the depth pass ran, which made ambient occlusion, reflections and depth of field pay for it too (they are not slower than before: 0.16 ms for the
  depth pass in the same session, 0.25 to 0.32 with the velocity). The depth pass has two pipelines and shaders (`aonormal`, `aovelocity`) and two kinds of image, chosen by `taa || motionBlur`.
- **The velocity is taken from the nearest pixel in the 3 by 3** and the history is read with a cubic filter. Without the dilation a moving thing's border pixels carry the background's velocity; without the cubic read
  the picture grows soft, because the history is read between pixels every frame. The cubic read took the pixels that differ from the settled picture from 95 to 53 in the moving-cube test.
- **Particles over the result, after the history is kept** (`ParticlePass::recordOver`, `particleover.*`): they have no velocity and the blend cannot tell them from what is behind. They are tested against the
  depth image in the shader. The shift of the projection is taken out of their position or their edges would shimmer, because nothing blends them. Glass stays in the scene pass: the same needs a variant of the
  whole material shader, and it is documented as the one thing that still takes the velocity of what is behind it.
- **Cost, honestly:** the TAA region went from 0.18 ms to 0.41 to 0.6 ms and the depth pass from 0.16 to 0.25 to 0.32 ms, so the frame with `taa` is 1.2 to 1.3 ms longer than without in the same session (it was 0.3
  with only the camera followed, in a faster machine state). That is the price of following objects; motion blur pays the depth pass and its own, `taa` off and `motionBlur` off pay nothing.
- **Machine state again:** the stress runs swung between 2.4 and 3.9 ms for the same scene during this work, so only runs alternated in one session are used, and the absolute numbers in the profiling notes are marked with
  the state they were taken in.
- **Not done:** velocity for glass and particles, and a depth history for rejecting what was uncovered (the colour range does that for now).

## Phase 19 - step 19.13: global illumination in screen space (2026-11-27)

- **The bounce is added in the scene's shader, from the last frame's picture.** The usual screen-space GI multiplies by an albedo image; this engine draws forward and has none, and writing one is another image
  from the scene pass. Instead the rays run before the scene is drawn, read the light from the picture of the last frame (the temporal anti-aliasing's result when it is on, else the scene image), and the scene's shader
  adds `light * diffuse colour` next to the ambient light: the colour of the surface is available there. The cost is a frame of lag, which the velocity of the hit takes out for things that move (the same velocity
  image as the temporal anti-aliasing).
- **Half size, four rays, a blend and a blur.** Eight rays of ten steps took 2.1 ms; four of eight took 1.3 ms and looked the same in the test scene, because the blend over frames does the averaging the rays would. The
  blend keeps nine tenths and clamps the history to the 3 by 3 around, as the anti-aliasing does, so what moved is not trusted for long. The history is the blurred result, so the blur is applied to it again each
  frame, which is soft but this light is soft.
- **No picture to read means black, not a read of something never drawn.** The first frame and the frame after the images it reads are made again clear the result and trace nothing (the null backend would refuse the read, and
  a GPU would read garbage): `SsgiPass::View::radianceReady`, set by the renderer when the picture has been drawn.
- **`Engine::renderToImage` draws a sequence for it too** (the same eight frames as for the temporal anti-aliasing), since the light is made from the frame before.
- **Not done:** more than one bounce by design (it feeds itself over frames, which is documented as a known effect), light from outside the screen, a depth-aware upsample from the half size (the blur does it), and
  glass and particles as receivers.

## Phase 19 - step 19.13b: light probes and the screen-space light, counted once (2026-11-27)

- **Rays that meet a surface replace the probes there.** The user asked whether Lens can do the combined approach (probes for the large scale, the screen for the detail). It had both and added them, which counts a wall
  next to a surface twice: once in the probe baked beside it and once by the rays. The trace now writes the share of its four rays that met a surface in the alpha it was not using; the filters carry it; the scene's
  shader scales the probes' light by one minus it. The test, a red wall by a white floor with and without each, shows 34.2 together where the two added are 47.1, and 45.2 without the rule.
- **The ambient light is not scaled the same way**: the probes replace it inside their box as before. Where the rays meet a wall, that part of the sky's light is hidden (what ambient occlusion also does), so the loss
  there is right, and with both on the ambient occlusion is partly redundant with it. Not merged: they are separate settings with separate costs.
- **A clear result means no hits**: the first frame, the sky and "off" all clear the alpha to 0 (a clear to 1 would take the probes' light away where nothing was found: the GPU test fails with it).
- **Still not done** (the rest of what the combination needs, none of it for static levels): probes that update while playing (needs the GPU to project a capture: no compute shader), a visibility weight so a probe does not
  light the room behind a wall, and more than one volume at a time.


## Phase 20 - the benchmark (2026-11-28)

What was built: `games/bench` (`lens_bench`), five scenes, a score, a stress ramp. The plan, the numbers and findings 1 to 27 are in `docs/benchmark.md`; this is why things are as they are. Where the user was not
asked (they said to take the best guess and note it), the guess is marked **guess**.

- **The theme changed twice.** A smugglers' cove (free libraries have no realistic houses) became the Drowned Docks, an abandoned waterfront at night with a street behind it, because the realistic buildings that
  are free (Sketchfab, personal use, downloaded with the user's token that is never printed or stored in the repository) are ruins, warehouses and apartment blocks.
- **A GPU test is not done by the CPU.** Where a feature is missing (displacement, decals, water, LOD) the scene is built without it and the gap is a finding. One marked exception: the sea is a loop of meshes made at load time.
- **Scores:** reference / measured x 10,000 per scene, weighted geometric mean overall. The reference is **this machine at ultra, 1080p**, from the median of three full runs (`tools/calibrate_bench.py` writes
  `References.inc`): the spread was under 5%, a run straight after gave 9,970 to 10,647 by scene and 10,283 overall. **Guess:** one reference table (not one per preset or resolution): other presets and sizes score
  against the same numbers, so they compare with each other.
- **`ultra` is "the most that is smooth", not "the most the machine survives".** 40,000 crates cost 38 ms a physics step; 6,000 cost 4.2 ms at 120 steps a second, which is what `ultra` uses (it was 240 steps in
  the skeleton). 480,000 rain particles cost 34 ms of CPU; 200,000 is used. 400 walkers took seconds because every query tests every collider; 80 are used. **Guess:** the user's "pushed to the limit and smooth"
  asks for the point where it is still smooth, and `--stress` shows the limit itself (avalanche 2x, patrol 1x, storm 4x of the reference load, each CPU-bound).
- **Stress ramp:** twice the reference measure, not "a frame over 33 ms" as first planned: the reference scenes are already at 36 to 80 ms. **Guess.**
- **Scenes are composed of parts** (`CargoYard`, `Patrol`, `Weather`, the street) so that the finale is the same code as the single scenes, not a copy. The parts take their counts from the preset times the run's load.
- **The street is tuned by eye** (which way a building faces, its size): the models carry no "front" (finding 27). The street doubled the frame time (16 to 36 ms): kept, as the stress and the case for LOD (finding 26).
- **Audit of the phase (done on the benchmark's code, as the user asked for one after every phase, with no list sent for approval since they said to decide):** duplicate helpers (`fit`, `addMesh`, a second random
  number function) in Docks.cpp and Street.cpp moved to Kit and Scatter, dead variables and a stray `(void)` removed from the avalanche and the street, a misplaced comment in Docks.hpp, `DocksParts::none()` instead of
  positional lists that silently left the new parts on (this had broken two tests), tests for `placePart` parts, `fitAt` and `placeMesh`. Debug, release, sanitize, profile, tsan and the window tests pass (1,656 tests); a
  flaky Collector timing test failed once under load earlier and passes alone. No memory errors turned up in the sanitize run.
- **Not done:** the street's quality (facades are flat, the yard is dark and bare, the crates look like plain boxes), sounds in the scenes (the audio assets are downloaded but not played), a second look at the
  loading steps (finding 12). They are tracked as work for the benchmark's second pass in phase 25.3, after the engine features they wait for.

| Earlier entry | Superseded by |
|---|---|
| Phase 20.1: "a first scene (preview)", the reference "calibrated in step 20.6" | the five scenes and the calibration above |
| the harbour/cove theme in the first benchmark notes | the Drowned Docks |

## Phase 21 - memory: compressed textures (2026-11-28)

- **ASTC in KTX2, made ahead of time, found by name.** `lens_texcompress` writes `wall.ktx2` beside `wall.jpg`; the loaders (`loadTexture`, glTF models, `loadTextureAsync`) read the copy instead of the picture when it is
  there. **Guess:** a sibling file (like a baked cache) over a manifest or an asset database: nothing to keep in step, nothing to change in a scene or a model file. The copy that cannot be read is skipped with a warning; a device
  that cannot sample the format decodes the original.
- **ASTC only, not BC7.** The machine, and every Apple GPU, has ASTC; Vulkan on desktop GPUs has BC. Writing a BC7 encoder is large and astcenc exists; BC7 comes with the second backend (phase 13). `Format` and the KTX2 reader are
  built so that adding it is a new row.
- **Colour 6x6 (0.44 bytes a pixel), normals and data 4x4 (1 byte).** **Guess**, from the look of the street at the end (no visible difference by eye) and from the size (17.9 GB became 3.6 GB). The same blocks are read as sRGB or
  linear by what the material asks, so the file does not say which (a texture used both ways is one file).
- **astcenc is fetched by the tool's own CMake, not with the engine's dependencies,** since only the tool uses it (`LENS_BUILD_TEXTURE_TOOL=OFF` skips it). It needs a release build: a debug one took minutes for three pictures.
- **KTX2 is written with a real data format descriptor,** so other tools read the files; the reader accepts only what the writer makes (one flat picture, ASTC 4x4 or 6x6, all levels, no supercompression) and refuses the rest with a
  reason. Every cut of a file is tested to be refused, never read past its end.
- **`textureMipSkip` is applied at load, to the pictures of files only.** Textures the game creates with `createTexture` are never reduced (a game's own picture is exactly what it asked for). Changing it does not shrink what is
  already loaded (it would need to remake textures under the materials that hold them: streaming's job).
- **Streaming (21.3) is deferred, not dropped.** The reason it was urgent was memory; compression took the benchmark world from 10 GB to 2.7 GB of GPU memory and the build from 15 s to 2.9 s. Streaming is for worlds that are
  larger than that; it is recorded in the roadmap with that condition.
- **Audit of the phase:** the new code was reviewed as it was written (the texture source is one place that decides between a copy and a picture; the null and Vulkan devices share the checks of a compressed level; the format
  tables are one set of `constexpr` functions). A test caught a real mistake on the way: the tests that make files used one folder in parallel (each now has its own).

| Earlier entry | Superseded by |
|---|---|
| "no compressed textures" (benchmark findings 5, 13, 16; roadmap phase 18 "compressed textures (BC7 and ASTC through KTX2)") | ASTC through KTX2 done in 21.1; BC7 with the second backend |

## Phase 22 - detail: levels of detail with a smooth change (2026-11-28)

- **Levels share the mesh's vertices.** A level is another list of indices over the same vertex buffer (what meshoptimizer's simplifier makes), so it costs only its indices (the benchmark: 10.6 million triangles in the full meshes, 2.0 at
  the coarsest level, 14 MB of indices for the biggest rock). **Guess:** over separate meshes per level (more freedom, more memory, and the vertex buffer would be bound again at every change).
- **Made ahead of time, kept in a `.lods` file beside the model.** Simplifying 100,000 triangles takes tens of milliseconds, hundreds of meshes would add seconds to every load; the file is read with the model, checked against the
  mesh it was made for (counts of vertices and indices), and ignored with a warning when it does not fit. The tool (`lens_meshlod`, with meshoptimizer, fetched by the tool's CMake only) keeps the normals and uvs as far as it can.
- **The error is a share of the mesh's radius,** so the same numbers are right at any scale; the renderer turns it into pixels with the distance of the mesh's middle and the largest scale of the entity: a level is used when its error covers
  at most `graphics.lodPixelError` pixels (1 by default). No per-object state or hysteresis: the cross-fade removes the need for it.
- **The change is a dithered cross-fade,** not an alpha blend: both levels are drawn opaque, each with the pixels the other leaves (screen-space noise, the same for the depth pass so the effects see the same picture). Alpha would need
  sorting and no depth writes. The cost is the triangles of two levels while a thing is in the band (half the allowed error wide). **Alternative not taken:** geomorphing (needs the vertices of both levels to correspond, which edge collapse does not give).
- **Shadows are not cross-faded** and use twice the pixels of error: a shadow is seen blurred, and a second set of casters would double the cost of the most expensive pass.
- **The instance data grew by a fade** (80 bytes for the scene pass, 144 with the motion). The shadow pass keeps its own 64-byte layout. Every instance has a fade of 1 outside a change.
- **Measured:** the docks at `ultra`, 1080p: 39.1 ms to 22.3 ms (GPU 36.8 to 19.8) with the street's 27.6 million triangles at 5.6 million, the picture the same by eye; the cross-fade adds about 1.2 ms. The benchmark's reference
  (`References.inc`) was NOT recalibrated: it stays the phase 20 baseline, so scores above 10,000 now show what the engine work gained.

## Phase 23 - the CPU side, first part (2026-11-28)

- **`Physics::move` prunes by the box of its reach before the expensive tests.** It built and tested every collider with a signed-distance search per sweep; now a collider whose box does not touch the mover's box grown by the motion and
  by what the push-outs can add is never swept. Same answers (a test with 300 far colliders and the wall, push-out and free cases), the patrol 28.9 to 8.3 ms. **Guess:** do this cheap and exact step before the index, so that the index's
  design is chosen with its real remaining cost (finding 22: the gathering of every collider on every query, 94 ms at eight times the walkers).
- **The spatial index is not started, on purpose:** it needs the engine to know when a collider moved, which `Scene::transform()` (a plain reference) cannot say. The three ways to get that are in the roadmap; the choice is a design
  decision about the public scene API and is left for when the phase starts properly, with the user's view if they give one.

## Benchmark glitches found and fixed (2026-11-28)

Reported: lights appearing and disappearing, the second scene with no ground and everything black, a blurred picture. What was found, and on which side:

- **Game side, the second scene black with no ground (the worst): asset names.** The engine allows one asset of a kind per name; the benchmark named its meshes, materials and sky ("apron", "road", "docks sky", "sea", each material by its file), so the
  second scene's calls failed (reported in `lastError`, a handle that is not valid) and it was built with default materials, no ground and no sky. The same bug made the crates of the avalanche white even in the first run (the same material was
  asked for again by every crate). Fixed: the assets of a scene belong to the scene (`SceneContext::makeMesh`, `makeMaterial`, `own`), are made without names, shared by look through a cache, and given back by `clear()`. Test: a second world in the same
  engine is as complete as the first. **Engine side, to note:** a name that is taken is only an entry in `lastError()`, easy to miss; a warning in the log when it happens would have shown this at once (roadmap, loose ends).
- **Both sides, lights popping: more than 128 lights.** The docks had about 190 point lights; the engine keeps 128, and chose the **nearest**, so a bright lamp 30 m away lost to a dim window at the door and lights switched as the camera moved. Fixed on
  the engine side: the 128 kept are the ones that **matter most** (brightness times reach squared over distance squared), listed nearest first as the tiles need; and on the game side: 70 lit windows, under the limit, and floodlights for the yard.
- **Game side, cameras inside things.** Two keys of the camera paths were inside the container stacks, and the finale's end looked at the back of the buildings (black): moved.
- **Depth of field is off in the benchmark presets.** One focus distance for a street that runs through many distances blurred most of the picture; the setting stays for a shot that wants it.

- **The camera went through things (also reported):** the paths were written by eye and the street, the containers and the cranes were not where they were imagined (the hero crane's boom crosses the road; the stacks are 10 m tall). Rather than adjust by eye again,
  `lens_bench --check-camera` walks every path through the boxes of every mesh (a new public `Assets::meshBounds` gives the boxes) and the paths were moved until it said clear (the street is now filmed from 7 to 8 m, at the far side of the road).
  It found a real bug on the way: the graffiti panels of the alleys were fitted by their thin width and came out 270 m tall (the big black walls). **Guess:** a check on the path over a collision-avoiding camera: an authored camera should not need to be pushed.
