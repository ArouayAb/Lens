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
