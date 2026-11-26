# Implementation plan

How each step of `docs/roadmap.md` will be built: what changes, how, and how it is checked. Written against the code
as it is today (HEAD plus the uncommitted phase 10 work). Public-API changes are marked **[API]**; they follow the ABI
rules in the README (plain types, no `std::` across the boundary, errors through return values). Every step ends with
tests, docs and one commit (only when asked).

Rules that apply to every step:
- **Golden images.** Pixel comparisons through `renderToImage` (the pictures of the demo scene and Collector) are the
  regression guard. A step that must not change the picture (refactors) has to reproduce it byte for byte; a step that
  changes it regenerates the references on purpose and says so.
- **Null backend first.** New rhi features are implemented in the null backend with validation (it throws on wrong use) and
  counters, so most logic is tested without a GPU. GPU tests skip when there is no device.
- **Validation clean.** the window end-to-end tests (`mise run test window`) must still print no validation messages.
- **Warning-free** in Debug and Release, `LENS_WARNINGS_AS_ERRORS=ON` in CI.

---

## Phase 10 - finish
**Changes:** none to engine code unless CI finds problems.
1. Push the branch; read the Linux and Windows logs.
2. Likely fixes: Linux package names, MSVC warnings (for example `getenv` C4996 in the examples), GLFW on Wayland/X11.
3. Add an **exports check** as a CTest: lists the exported symbols of the built library (`nm -gU` on macOS, `nm -D` on Linux,
   `dumpbin /exports` on Windows) and fails if anything other than `Lens::createEngine`, `version`, `lastError` is
   exported. Today this is checked by hand.
4. Add the "install, then build a consumer with `find_package(Lens)`" check to CI on all three systems.

**Done when:** CI is green on three systems.

---

## 11.1 Texture quality
**Why first:** visible, backend-only, and the sampler work is needed by every later material feature.

**Changes**
- **rhi** (`Resources.hpp`, `Types.hpp`): `TextureDesc` gets `mipLevels` (0 = full chain) and a `SamplerDesc` (min/mag filter,
  mip filter, wrap U and V, `anisotropy`). `Format` keeps `Rgba8Srgb` for colour and `Rgba8Unorm` for data.
- **Vulkan** (`Image.cpp`, `Texture.cpp`, `Device.cpp`): `ImageInfo.mipLevels`; image view `levelCount`.
- **Public** [API] (`Assets.hpp`): `struct TextureOptions { bool mipmaps = true; Filter filter; Wrap wrapU, wrapV; float anisotropy = 16; }`
  and overloads `createMaterial(w, h, pixels, name, options)` and `loadMaterial(path, name, options)`. Old signatures remain.
- **glTF importer:** reads the sampler (wrap and filter) of each texture into `TextureOptions`.

**How**
1. Mip count = `floor(log2(max(w, h))) + 1`.
2. Upload level 0 through the staging buffer as today, then generate the other levels on the GPU with a `vkCmdBlitImage` chain:
   for level i, transition i-1 from TRANSFER_DST to TRANSFER_SRC, blit it to i with a linear filter, and at the end move every level to
   SHADER_READ_ONLY. Check `vkGetPhysicalDeviceFormatProperties` for linear-filter blit support; if the format lacks it, fall back to one level.
3. Sampler: `mipmapMode = LINEAR`, `maxLod = mipLevels`, and `anisotropyEnable` with `maxAnisotropy = min(requested, limits.maxSamplerAnisotropy)`.
   The device feature `samplerAnisotropy` is enabled in `Device.cpp` when the GPU offers it (MoltenVK does).
4. The null backend records the description, validates (`mipLevels` within range, positive size) and counts mip levels.

**Checks**
- Unit tests: mip-count formula (including non-power-of-two sizes such as 100 x 37), description validation, defaults.
- GPU test: a checker floor seen at a grazing angle; with mipmaps the neighbouring-pixel difference in the far band drops sharply (a shimmer/moire metric).
- New golden images (regenerated on purpose); validation-clean selftest.

---

## 11.2 Engine settings v1 and stats v1
**Part A - Settings [API]** (`include/lens/Settings.hpp`)
- `struct GraphicsSettings { bool vsync; WindowMode windowMode; SizeI windowSize; float anisotropy; ... }` (MSAA etc. added by later steps)
  and `struct EngineSettings { GraphicsSettings graphics; DeveloperSettings developer; }` (input and audio sections arrive later).
  Plain data with defaults.
- `struct Capabilities { float maxAnisotropy; int maxMsaaSamples; std::vector-free list via pointer+count of display modes; ... }`
  filled by the backend, read-only for the game.
- On `Engine`: `settings()`, `capabilities()`, `defaultSettings()`, `applySettings(const EngineSettings&)` which returns a result
  struct (`applied`, `needsRestart`, `clampedFields` bitmask), and free functions `loadSettings(path, out)` / `saveSettings(settings, path)`.
  `EngineConfig` keeps creation-time choices and gains an initial `EngineSettings`.

**How**
- `internal/engine/SettingsImpl`: clamps every field against `Capabilities` and returns what was changed.
- **vsync:** add `RenderTarget::setVsync(bool)` for window targets; the Vulkan target rebuilds its swapchain with the new present mode
  (`Swapchain.cpp::choosePresentMode` takes the flag: on = MAILBOX or FIFO, off = IMMEDIATE if offered). The existing resize path
  already rebuilds; this reuses it.
- **window mode:** `Window::setMode` (windowed, borderless, fullscreen) with GLFW monitor calls; resolution through the existing `resize`.
- **anisotropy:** textures keep their `SamplerDesc`; `AssetsImpl::refreshSamplers()` waits for the GPU and rewrites the material bind groups.
- **Persistence:** `nlohmann_json` (already a dependency, hidden inside the library). Versioned file (`"version": 1`); every key optional;
  unknown keys ignored; invalid values clamped, not errors.

**Part B - Stats [API]** (`include/lens/Stats.hpp`, `engine->stats()`)
- `struct EngineStats` with frame time (latest, average, min, max, 1% low), FPS, frame count, per-stage CPU times (events, scripts, record, present/wait),
  draw calls, triangles, entity count, mesh/texture/material counts, GPU memory used and budget, memory per asset kind, process memory and process CPU load.
- **Frame timing:** `std::chrono::steady_clock` scopes around each stage in `EngineImpl::beginFrame/endFrame`; a ring buffer of the last 120 frames for the statistics.
- **Draw calls and triangles:** `Renderer::drawFrame` returns a small `RenderStats`.
- **GPU memory:** `Rhi::Device::memoryUsage()` (new). Vulkan answers from `vmaGetHeapBudgets`; the null backend from the bytes it counts.
- **Asset memory:** `AssetsImpl` adds up bytes when creating buffers and textures (including mips).
- **Process memory and CPU load:** one small function per OS (`task_info`, `/proc/self/statm`, `GetProcessMemoryInfo`; `getrusage` / `GetProcessTimes` for CPU time divided by wall time once per second).
- Collection is behind `developer.collectStats`; when off only the frame counter runs.

**Part C - The dev overlay (engine side, optional)**
- `DeveloperSettings` gets `overlay` (bool) and `overlayKey` (default F3; `Key::Count` = no key). When the key is set the engine reads it only for this toggle.
- A built-in 8x8 public-domain bitmap font (a 1 KB table in `internal/`) is turned into an atlas texture at startup; a white pixel in the atlas serves solid rectangles. No font file, nothing to find on disk.
- A small `OverlayRenderer` in `internal/engine/` builds one vertex array per frame (quads with position, uv and colour) in a CPU-writable buffer per frame in flight and draws it at the end of the scene pass, after the 3D objects, so it also appears in `renderToImage` and screenshots.
- It needs the first part of the 11.5 pipeline generalisation: `PipelineDesc.vertexLayout` (attributes with format and offset, stride) and `blend` (none / alpha), plus a depth-less pipeline; the default layout stays the mesh layout so nothing else changes. A new `overlay.vert/.frag` pair draws in pixel coordinates (push constant: screen size).
- Content: FPS and frame time with min/max, a frame-time graph of the last 120 frames, stage times, draw calls and triangles, GPU and process memory, CPU load, GPU name, backend, vsync mode.
- Tests: layout and atlas unit tests (glyph coverage, quad counts for a string), null-backend draw counts with the overlay on and off, a screenshot test that finds overlay pixels in the top-left corner.

**Checks:** clamping, defaults, partial-file and unknown-key loading, save/load round trip, `applySettings` result flags; vsync change causes exactly one
swapchain recreation (the selftest already counts "Swapchain recreated"); stats: frame count grows, draw calls equal the null backend's counters, memory grows
after loading a model.

---

## 11.3 MSAA
**Changes**
- **rhi:** `PipelineDesc.samples`, render targets created with a sample count; `Capabilities.maxMsaaSamples`; setting `graphics.msaa` (1, 2, 4, 8, clamped).
- **Vulkan:** a multisampled colour image and a multisampled depth image per frame in flight; `VkRenderingAttachmentInfo.resolveMode = AVERAGE` resolving into
  the swapchain image (or the offscreen image); pipelines set `rasterizationSamples`; `Image` takes `samples`.
  Samples are limited to `framebufferColorSampleCounts & framebufferDepthSampleCounts`.
- **Renderer:** `rebuild()` recreates the target resources and the pipeline when the setting changes.

**How:** the barriers change slightly (the multisampled image goes UNDEFINED to COLOR_ATTACHMENT, the resolve target is the old colour attachment), and the
offscreen target gets the same path, so tests and screenshots can use MSAA.
**Checks:** null backend validates that pipeline and target sample counts match (mismatch throws); pixel test: edge pixels of the cube take intermediate colours at 4x
(count distinct colours in an edge band) while interior pixels equal the 1x picture; validation-clean selftest at 4x.

---

## 11.4 Lights
**Changes** [API]: `DirectionalLight { direction, color, intensity }`, new `PointLight { color, intensity, radius }` (position from the entity's transform),
`Scene::setPointLight/hasPointLight/pointLight`, `Scene::setAmbient(Color)`; the scene-file loader reads `"light"` and `"pointLight"`.
**How**
- `FrameUniforms` grows: ambient, light counts, one directional light, an array of up to 16 point lights (`vec4 positionRadius`, `vec4 colorIntensity`).
  Structures are kept at multiples of 16 bytes (std140) and `static_assert`ed against the shader's expected size.
- The renderer gathers the lights each frame; with more than 16 point lights it keeps the 16 closest to the camera.
- `mesh.frag` loops over the lights: Lambert diffuse with attenuation `saturate(1 - (d / r)^4)^2 / (d^2 + 1)`.
**Checks:** light-selection unit tests (limit and ordering), uniform size assertions, golden image with a coloured light; Collector's hazards get red point lights as a live demo.

---

## 11.5 Multi-pass renderer, flexible pipelines, shader tooling, GPU timing, debug drawing
This is the structural step; everything after it builds on it.

**Changes**
- **rhi pipelines:** `PipelineDesc` gets a `vertexLayout` (attributes: location, format, offset; stride; per-vertex or per-instance), `blend` (none, alpha),
  `depthWrite`, `topology` (triangles, lines), `depthBias`. A preset `VertexLayouts::mesh()` keeps today's behaviour.
- **rhi render textures:** `Device::createRenderTexture(desc)` makes a texture that can be an attachment and sampled later. `CommandList::beginRendering` takes an
  explicit list of colour/depth attachments and load/clear operations instead of implicitly drawing to the target.
- **Automatic layout tracking in the backend:** each Vulkan texture remembers its current layout and last use; when a pass uses it differently (attachment, then
  sampled), the backend inserts the barrier. Passes never mention barriers, which keeps Metal/D3D12 possible.
- **Renderer:** an ordered list of passes (`ScenePass`, later `ShadowPass`, `TonemapPass`, `UiPass`) each with `record(commandList, frameContext)`. Not a full frame graph:
  the order is written by hand, resources are named in a `FrameContext`.
- **Shaders:** `resources/shaders/include/*.glsl` holds the shared structs (`FrameData`, light data); glslc `-I` with `GL_GOOGLE_include_directive`; the CMake compile step
  uses glslc's dependency file so editing an include rebuilds the shaders.
- **Reflection:** SPIRV-Reflect (single file, fetched, kept inside `internal/`) reads the embedded SPIR-V when a pipeline is created and checks vertex inputs against
  the vertex layout and uniform block sizes against `sizeof` of the C++ structs; a mismatch throws a message that names the shader and the field.
- **Dev tools T2:** `VK_EXT_debug_utils` labels around each pass (visible in RenderDoc and Xcode captures); a timestamp query pool per frame in flight, read back the
  next frame, exposed as `EngineStats::gpuPassTimes` (a fixed array of name and milliseconds).
- **Dev tools T4:** `engine->debug()` with `line`, `box`, `sphere`, `axes`, `frustum`; a CPU-writable vertex buffer per frame in flight (grown when needed), a line pipeline,
  drawn at the end of the scene pass and cleared each frame; a developer setting turns it on.

**How to stay safe:** do the refactor in two commits. First the pass structure and the automatic barriers with the picture unchanged; the golden images must stay
byte-identical. Then reflection, timing and debug drawing.
**Checks:** null backend throws when a texture is sampled while it is a render target, or when sample counts mismatch; reflection tests with deliberately wrong structs;
timing smoke test (every pass reports a non-negative time); debug-draw test checks the vertex counts.

---

## 11.6 PBR materials (done, see docs/poc-decisions.md)
**Changes** [API]
- `TextureHandle` plus `Assets::createTexture/loadTexture` (colour space: sRGB or linear), so textures can be shared by materials.
- `MaterialDesc { baseColor texture and factor, metallic, roughness, metallicRoughness texture, normal texture and scale, emissive texture and factor,
  occlusion texture and strength, alphaMode (opaque, mask, blend), cutoff, doubleSided }`; `Assets::createMaterial(const MaterialDesc&)`. Old overloads become shortcuts.
- `Vertex` gets a `tangent` (public struct in `Geometry.hpp`, so this raises the library to 0.2.0 and is recorded in the docs).
- glTF importer: reads every texture with the right colour space, the factors, alpha mode and double-sidedness; deduplicates images; takes tangents from the file or
  generates them per triangle.

**How**
- One bind group per material: five texture slots (with 1x1 fallback textures: white, flat normal, and so on) plus a small uniform buffer with the factors.
- `mesh.frag`: Cook-Torrance with GGX distribution, Smith-Schlick geometry, Schlick Fresnel, `F0 = mix(0.04, baseColor, metallic)`; the lights from 11.4;
  a constant ambient term until image-based lighting exists; normal mapping through the TBN matrix; emissive added at the end.
- Alpha mask: `discard` below the cutoff. Alpha blend: transparent objects are sorted back to front and drawn after the opaque ones with the blend pipeline from 11.5.
**Checks:** a generated sample model (a grid of spheres from rough to smooth and from dielectric to metal, with a normal map) as importer test and golden image; default values
unit tests; texture/buffer counts on the null backend.

---

## 11.7 HDR and tone mapping
**Changes:** `Format::Rgba16Float`; setting `graphics.toneMapping` (none, Reinhard, ACES) and `exposure`.
**How:** the scene pass renders into an HDR render texture (MSAA resolves into it). A `TonemapPass` draws a fullscreen triangle (`gl_VertexIndex`, no vertex buffer) that applies
exposure and the operator and writes to the swapchain (or the offscreen image, so `renderToImage` still returns the final sRGB picture).
**Checks:** a very bright light no longer clips to flat white with ACES; golden images at two exposures; unit test that the tone-map curve is monotonic (a CPU mirror of the function).

---

## 11.8 Shadow maps
**Changes:** setting `graphics.shadowQuality` (off, 1024, 2048, 4096); `depthBias` in the pipeline description (11.5); a sampler with depth comparison.
**How**
- `ShadowPass` renders the scene's opaque meshes from the directional light into a depth render texture with a depth-only pipeline (`shadow.vert`, no fragment shader).
- The light's orthographic matrix is fitted around the camera view and the scene's visible bounds (each mesh keeps a bounding box in `AssetsImpl`). One cascade first; cascades later.
- The main shader samples the map with comparison and a 3x3 PCF; constant plus slope-scaled depth bias and a small normal offset against acne and peter-panning.
- The per-frame uniform gets the light's view-projection; the shadow map is bound in set 0.
**Checks:** null backend: pass present only when shadows are on; golden image: the floor under a cube is darker; moving the cube moves the shadow; shadow quality off skips the pass;
validation-clean.

---

## Phase 12

**12.1 Scene hierarchy (done; what was built differs in two places, see `poc-decisions.md`: the world matrix is worked out on demand, and import has no flattening option).** A `Parent` component; `Transform` becomes the local transform; `Scene::setParent(child, parent, keepWorld)`, `worldTransform(entity)`.
A world-matrix pass runs after scripts and before rendering (dirty flags, parents before children through a depth ordering). Destroying a parent destroys its children.
glTF import keeps the node hierarchy (an option still flattens it). The renderer uses world matrices. Tests: parenting maths, cascade destroy, reparent with keepWorld.

**12.2 Text and HUD (done; see `canvas.md` and `poc-decisions.md`: glyphs are baked per font and size on demand, not once at startup, and a `UiPass` is the overlay pass).** `stb_truetype` bakes an ASCII glyph atlas at startup from a small font embedded in the library (open licence, recorded in the docs).
An immediate-mode canvas [API]: `engine->canvas().text(x, y, size, color, "...")`, `rect(...)`, cleared every frame. A `UiPass` after tone mapping draws batched quads
(dynamic vertex buffer, alpha blend, orthographic projection in pixels, DPI scale from framebuffer vs window size). Dev tools T3 (overlay) and T5 (inspection) are built on it.
Tests: text width metrics, golden image of a text line.

**12.3 (done; see `input.md` and `poc-decisions.md`) Input.** Gamepad through GLFW's gamepad API; `Input::gamepad(i)` (buttons, axes with dead zones, connected state); `InputSink` gets gamepad events so tests can simulate one.
An action map [API]: `bind("jump", Key::Space)`, `isActionDown("jump")`, `actionValue("move.x")`; bindings are saved in the settings' input section. Text-input characters for UI.

**12.4 Physics level 1 (queries).** Components `Collider { shape (box, sphere, capsule), size, offset, isTrigger, layer, mask }`. An internal `PhysicsWorld` with a broad phase (dynamic AABB tree)
and analytic shape tests. `Scene::raycast`, `overlapSphere`, `overlapBox` [API]. Collector's circles move to this API. Tests: each shape pair against brute force, ray casts against analytic cases.

**12.5 Physics level 2 (collision and movement).** The engine loop gets a **fixed time step** (accumulator, 60 Hz, at most 8 steps per frame) running between scripts and rendering.
Contact and trigger events delivered to scripts (`Script::onCollisionEnter/Exit`, `onTriggerEnter/Exit`). A kinematic character controller (capsule sweep, slide along walls, step up small ledges).
Tests: sliding along a wall, trigger enter/exit order, deterministic stepping.

**12.6 Audio.** miniaudio (single header, hidden inside the library). `Audio` interface [API]: `loadSound(path)`, `play(sound, params)` returning a voice handle (volume, pitch, loop, 3D position
with the active camera as listener), music streaming, master/music/effects groups tied to the settings' audio section. A null audio device for headless tests.

**12.7 Physics level 3 (rigid bodies).** `RigidBody { static, kinematic, dynamic; mass; friction; restitution }` on the same `Collider`. Jolt Physics fetched and linked statically, wrapped in `internal/`, no Jolt
type public. Bodies are created from components, transforms are synchronized each step (dynamic bodies write the entity's transform, kinematic and script movement write the body),
joints through a small [API]. Tests: a stack of boxes settles, a ball bounces to an expected height range, two runs with the same input are identical.
