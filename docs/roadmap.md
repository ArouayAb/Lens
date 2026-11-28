# Lens roadmap

What is done, what comes next and in which order. Each step ends the same way: tests (a unit test file for every class, integration and
public API tests where a user can reach the feature, an end-to-end test where a built program shows it; see `docs/testing.md`), Collector or another example using the feature where it makes sense,
the docs updated, and one commit.

Priorities (decided 2026-11-25): shippable first, then **graphics (textures and shaders)**, then **engine settings**
growing alongside, then the engine features for games (hierarchy, text, input, audio, **physics in three levels**).
Second backend and ray tracing are low priority.

## Done

| Phase | What |
|---|---|
| 0-1 | Port to macOS, cleanup, rename to Lens |
| 2-8 (poc) | Module split, 3D rendering, API-neutral rendering interface (rhi) with Vulkan and null backends, input, clock, headless rendering, ECS scene, assets, glTF import, scripts, JSON scenes |
| 9a | Own math types in `core` (GLM removed from the engine) |
| 9b | One shared library with a strict ABI-safe public API (`include/` public, `internal/` private), examples, install and CMake package |
| 9b+ | Collector, a small game that uses only the public API |
| 10 (part) | Shaders embedded in the library; a CI workflow for Linux, macOS and Windows was written and removed on 2026-11-27 (Linux and Windows still unverified) |

## Phase 10 - Shippable (finish)
- Build and test on Linux and Windows by hand, and fix whatever the first builds show.
- Run the "install and use the package" check on every platform.
- Parked: ship the Vulkan loader next to the library with the system loader as fallback (needs run-time loading, see
  `docs/poc-decisions.md`, phase 9c).

## Engine structure and tooling (inserted before 11.7, decided 2026-11-25)
Before more features, the engine's startup is split so that every part has one reason to change, and the game stops writing the bootstrap and the main loop itself.

| Step | What |
|---|---|
| A1 | **(done)** `BackendSelector` (which device, with the Auto fallback) and `CapabilityProbe` (what the machine supports) |
| A2 | **(done)** `SettingsController` (limit and put settings into effect), `StatsRecorder` (what is measured), `DeveloperTools` (overlay, controls, debug shapes, frame rate in the title) |
| A3 | **(done)** `FrameLoop` (time, frame count, quit), `Bootstrap` (the one place that knows the startup order), and `EngineConfig` split into `window`, `device`, `clock` and `settings`; `showFrameRate` became the setting `developer.frameRateInTitle` |
| B1 | **(done)** `Entity` base class with hooks, `LENS_ENTITY` registration, `spawn`, scene files by type name; replaces `Script`; the handle `Entity` is now `EntityId` |
| B2 | **(done)** `CommandLine`, `ProjectConfig` (`lens.json`), `Application` and `runApplication` / `Lens::main`: the engine owns `main` and the loop; the engine owns the player's settings file (`EngineConfig::settingsFile`, `Engine::saveSettings`/`loadSettings`) |
| B3 | **(done)** The optional `Game` hook for game-wide logic (`LENS_GAME`), and the CMake helper `lens_add_game` (also in the installed package) |
| B4 | **(done)** Collector (now with a `CollectorGame`, its old `Game` class is `Round`), hello, demo and textures rewritten on this model; tests and docs (`docs/entities.md` replaces `docs/scripting.md`) |
| C1 | **(done)** **End-to-end tests as real tests:** a doctest executable `lens_e2e_tests` (in `tests/e2e/*.test.cpp`) with a small cross-platform process helper (run a program, capture output, exit code), the image comparison and golden picture in C++, the window self-tests, and the install-and-use check as test cases; `selftest.sh`, `render_and_compare.py`, `image_diff.py` and the regular-expression `add_test` lines go away |
| C2 | **(done)** **Tooling in a structured form:** `CMakePresets.json` (debug, release, window and coverage then; debug, release and sanitize now) used by mise and an IDE alike; `scripts/` becomes `tools/` with a README; obsolete tools removed |

## Phase 11 - Graphics: textures and shaders
Order chosen so that each step is visible, and so that the settings system arrives together with the first options that
need it.

| Step | What | Notes |
|---|---|---|
| 11.1 | **Texture quality (done):** mipmaps, anisotropic filtering, sampler settings (filter, wrap), correct sRGB vs linear data | Backend only at first; the options become settings in 11.2 |
| 11.2 | **(done)** **Engine settings, version 1** (see below): graphics section with vsync modes, anisotropy ceiling, window mode and size; apply at run time; save and load. **Stats v1.** **The engine's optional dev overlay** (built-in bitmap font, minimal 2D pipeline with vertex layouts and alpha blending, toggled by a developer setting and an optional key) | vsync is hard-coded today (MAILBOX, else FIFO). The overlay pulls the first part of 11.5 (vertex layouts, blending) forward, and 12.2's text canvas reuses it |
| 11.3 | **(done)** **MSAA** (anti-aliasing), a setting | Multisampled targets that resolve at the end (since 11.7 the Renderer owns it: the scene is drawn into a multisampled render texture) |
| 11.4 | **(done)** **Lights:** colour and intensity, several lights, point lights | Per-frame light array in the uniform buffer, shader loop |
| 11.5 | **(done)** **Shader tooling, GPU timing, debug drawing:** shader reflection checks, shader includes, debug labels and GPU timestamps, `engine->debug()` | Render textures, layout tracking and an ordered pass list moved to 11.7, their first real user |
| 11.6 | **(done)** **PBR materials:** base colour, metallic-roughness, normal map, emissive, occlusion, with factors; alpha modes and double-sided; the glTF importer keeps that data | Library version 0.2.0 (`Vertex` got a tangent) |
| 11.7 | **(done)** **HDR and tone mapping:** the scene is drawn in 16-bit floating point into a render texture, anti-aliased by the Renderer, and a tone mapping pass (ACES, Reinhard, Neutral, Linear, with an exposure in stops; both settings) brings it into the target; the overlay is drawn after it | Brought render textures, automatic layout changes and the ordered pass list (Scene, Tone mapping, Overlay); the targets no longer anti-alias |
| 11.8 | **(done)** **Shadow maps** for the sun, quality as a setting (`graphics.shadows`: off, low 1024, medium 2048, high 4096); **HDR on/off** as a setting (`graphics.hdr`) | The first depth-only pass: depth textures in the rendering interface, a pass list of Shadows, Scene, Tone mapping, Overlay |
| 11.9 | **(done)** **Image-based lighting (opt-in):** `Scene::setEnvironment` with a sky made from colours (`createSkyEnvironment`) or an equirectangular `.hdr` (`loadEnvironment`); it lights things from all around (nine numbers of spherical harmonics for the diffuse part, a blurred cube for the reflections, which is what fixes dark metals) and is the background; setting `graphics.environment` (default on, but a scene has no environment until it sets one) | Cube render textures with faces and mip levels in the rendering interface; an Environment pass before the first frame that has the environment; Collector uses a sky (key `F6`) |
| later | Bloom, SSAO, optional game-supplied shaders / custom materials | |

## Engine settings (starts in 11.2, grows with the features)
Today `EngineConfig` is only what is needed to *create* the engine (title, window size, headless, backend). A game also needs
**settings that the player changes while playing** and that the game can read, show in an options menu, save and restore.

- **One plain-data struct, `EngineSettings`, in the public API.** Sections grow over time:
  - *graphics:* vsync, window mode (windowed, borderless, fullscreen), resolution and render scale, MSAA samples, anisotropy,
    shadow quality, field-of-view limits, HDR/tone mapping;
  - *input:* mouse sensitivity and inversion, gamepad dead zones, **key and button bindings** (named actions mapped to
    keys, mouse buttons and gamepad inputs);
  - *audio and outputs:* master, music and effects volumes, output device;
  - *developer:* statistics collection on/off, overlay visible, which panels, graph history length, log level.
- **The game consumes it:** `engine->settings()` to read, `engine->applySettings(newSettings)` to change (applied at the next
  frame, or immediately where possible, for example vsync or resolution), and `engine->defaultSettings()`.
- **Capabilities:** the engine reports what this machine supports (highest MSAA, maximum anisotropy, display modes, whether
  HDR works), so an options menu only offers valid choices, and invalid values are clamped, never an error.
- **Saving and loading:** helper functions that read and write a small JSON file at a path the game chooses (the engine does
  not decide where a game stores its files). The file may hold only some fields; missing ones keep their defaults, so old
  files keep working when settings are added.
- **Change notification:** the game can ask what changed after `applySettings` (for example "needs restart").
- **Kept separate from `EngineConfig`:** creation-time choices stay in `EngineConfig`; anything the player may change at run
  time lives in `EngineSettings`.
- Version 1 (11.2) holds the graphics section and the save/load mechanism; input (mouse, gamepad, bindings) arrived with 12.3, physics with 12.7 and audio with 12.6 (master, music and effects volumes, mute).

## Developer tools (a track that runs through phases 11 and 12)
Tools to see what the engine is doing, so graphics and physics work can be measured instead of guessed.
Principles: **statistics first, drawing them later** (the numbers are a plain-data struct in the public API, readable by
code, tests and the headless engine; the on-screen overlay only arrives once there is text rendering); **cheap when off**
(a setting, and no cost beyond a few counters when disabled); **no third-party types in the public API**.

| Tool | What | Arrives with |
|---|---|---|
| **T1 Stats v1** | `engine->stats()`: frame time (latest, average, min, max, 1% lows) and FPS; frame counter; time spent per stage (events, scripts, scene update, recording, present/wait); draw calls and triangles per frame; entity and asset counts; **memory**: GPU memory in use and the budget the driver gives us (from the allocator), memory per asset kind (meshes, textures), process memory (from the OS); process **CPU load** (from the OS) | 11.2, next to the settings, so later graphics features can be measured as they are added |
| **T2 GPU timing and labels** | GPU time per pass through timestamp queries (so MSAA, shadows, PBR show their cost); named debug regions so captures in RenderDoc and Xcode show readable pass names | 11.5, when passes exist |
| **T3 On-screen overlay** | Frame-time graph and the T1/T2 numbers drawn over the game, an optional feature of the engine itself, switched by a developer setting (and an optional toggle key, F3 by default, which a game can disable); an engine log shown on screen | 11.2, with a built-in bitmap font so it needs no font file; GPU times join it at 11.5 |
| **T4 Debug drawing** | Lines, boxes, spheres and axes drawn for one frame by code (`engine->debug().line(...)`); bounding boxes, cameras, lights; physics colliders and contacts when physics arrives | after 11.5 (needs the generalised pipelines); colliders with 12.4 |
| **T5 Inspection** | List of entities and their components, asset list, setting values, printable as text and shown in the overlay; screenshot and "capture the next frame" helpers (offscreen rendering exists already) | 12.2 onward |
| **T6 Profiler hooks** | Scoped timers games can place in their own code, shown next to the engine's (**done in 15.1**: `engine->profiler()`, `LENS_PROFILE`, `developer.profiler`); **15.2 done:** the history of the last frames and the hitch captures; **15.3 done:** the recording of a run, `Profiler::save` and `--profile-out` (CSV, Chrome trace, summary); **15.4 done:** per-pass counters and the overlay pages (scopes, GPU and passes, physics, hitch marks on the graph); **15.5 done:** `lens_profile_compare`, the stress program `lens_stress` and the baselines in `tools/baselines/phase15` (`docs/profiling.md`) | phase 15 |

Limits to be honest about: a portable "GPU usage percent" does not exist in Vulkan; what we can report honestly is GPU
frame time per pass and GPU memory use and budget. CPU load and process memory use platform calls (one small
implementation per operating system, behind the same function).

## Phase 12 - Enough engine to make a game
Physics is built in three levels, all of them, one after the other.

| Step | What | Notes |
|---|---|---|
| 12.1 | **(done)** **Scene hierarchy**: parent/child transforms (`Scene::setParent`, `parent`, `children`, `worldMatrix`, `worldTransform`), destroying a parent destroys its children, imported glTF nodes keep their hierarchy under one root entity, scene files have `"parent"` | Colliders and attachments need world transforms. Collector's `Attached` workaround is gone; `lens_inspect` shows parents |
| 12.2 | **(done)** **Text and HUD for games:** a public immediate-mode canvas (`engine->canvas()`: text, rectangles, `measure`, any size, alignment, new lines, fonts from .ttf files with `Assets::loadFont`) on top of the overlay's 2D pass, in screen units that follow the window and its pixel density | The overlay (11.2) already has the 2D pipeline and an embedded anti-aliased font (Roboto Mono, baked with stb_truetype); Collector has a HUD (coins, lives, time, the result of a round, a line about the last settings key); the window title no longer carries its status |
| 12.3 | **(done)** **Input:** gamepads (up to 4, GLFW's controller database), more keys and the side mouse buttons, **actions** (`engine->actions()`: buttons and axes with default bindings, rebinding at run time, the player's choices saved in the settings file), the `input` settings (mouse sensitivity, invert Y, gamepad dead zone), and the list of controls made from the actions | See `docs/input.md`. Collector's movement, restart and quit are actions (keys, left stick, d-pad). Cursor capture existed already |
| 12.4 | **(done, together with 12.5)** **Physics level 1: queries.** Colliders (box, sphere, capsule, with triggers and groups), `raycast`, `raycastAll`, `sphereCast`, overlap tests, `screenRay` | Our own code (`docs/physics.md`). Collector's hand-written circles are gone: the player, coins, hazards and walls have colliders |
| 12.5 | **(done, together with 12.4)** **Physics level 2: collision and kinematic movement.** Trigger and collision events for entities (`onTriggerEnter` ...), `Physics::move` (a sphere or capsule that slides along walls), the **fixed time step** (`onFixedUpdate`) | Collector's player is moved by `move`, and its pickups and hits are overlap tests |
| 12.6 | **(done)** **Audio.** Sounds as assets (WAV, MP3, FLAC, Ogg Vorbis; in memory or streamed), `Audio` with `play`, `playAt`, `playMusic` (crossfade), voices as handles, two buses, 64 voices, the `AudioSource` part that follows its entity, the active camera as listener, the `audio` settings (master, music, effects, muted), scene files with `sounds` and `audioSource`; no device is not an error | miniaudio (one header) and stb_vorbis, hidden inside `internal/` (`AudioImpl`, `SoundFile`). Collector has real sounds (CC0) and music, and the volume key `F7`. Effects, occlusion and Doppler are follow-ups. See `docs/audio.md` |
| 12.7 | **(done)** **Physics level 3: rigid-body dynamics.** `RigidBody` (static, dynamic, kinematic; mass, friction, restitution, damping, gravity scale, lock rotation, continuous), gravity, forces, impulses, torques, velocities, sleeping, stacking; the physics runs in fixed steps at a rate that is a setting (`physics.stepsPerSecond`, `physics.timeScale`) and is drawn blended between steps | Jolt Physics, wrapped inside `internal/` (`RigidBodyWorld`). The same `Collider` gives the shape. Joints are a follow-up. See `docs/physics.md` |

## Phase 15 - Profiling (done, 2026-11-27)
Measure first, so that every later step is justified by a number. See `docs/profiling.md`.

| Step | What |
|---|---|
| 15.1 | **(done)** Scoped timers (`engine->profiler()`, `LENS_PROFILE`, `developer.profiler`), the engine's own parts timed, and the physics statistics |
| 15.2 | **(done)** The history of the last frames and the capture of the frames around a hitch (`developer.historyFrames`, `developer.hitchMs`) |
| 15.3 | **(done)** Recording a whole run and saving it: `frames.csv`, `trace.json` (Perfetto) and `summary.json`; `--profile-out`, `--profile-frames`, `--profile-warmup` |
| 15.4 | **(done)** What each pass drew in the statistics, and the overlay pages (scopes, GPU and passes, physics) with hitch marks on the graph (`developer.overlayPageKey`) |
| 15.5 | **(done)** `lens_profile_compare`, the stress program `lens_stress`, and the baselines of the engine before the work on speed (`tools/baselines/phase15`), with a measure of how much identical runs differ |

## Phases 16 to 20 - Speed, scale and a benchmark (planned, decided 2026-11-27)
The aim: push the engine to its limits (a benchmark with scenes and movement, in the manner of 3DMark), after the engine has been made fast, since the sooner the speed work is done the less of
it every later feature needs. Phases 13 and 14 are deferred for this. The order: the foundations for speed first, so that the features after them are written on them.

| Phase | What |
|---|---|
| **16 Performance foundations** (done: 16.1 build flags and allocation counters, 16.2 memory and what the profile found, 16.3 threads for the physics with a ThreadSanitizer preset; see the decision log, "Phase 16") | The arena, the engine's own thread pool and the SIMD layer were **left out of phase 16**: none had a user yet. They come with culling in phase 17, where they are measured on a real loop |
| **17 Scale** (17.1 culling, 17.2 instancing and 17.3 (materials, body limit, queries, 128 lights with tiles) done: see the decision log, "Phase 17") | Frustum culling (main pass and shadow pass), done; GPU instancing, done; capacity, done: 128 point lights (a tile grid), the rigid-body limit as a setting, the number of materials and the cost of physics queries |
| **18 Performance, engine-wide** (done: the GPU look and the light-loop fix, 18.2 loading in the background; parallel recording waits until the CPU is the limit; see the decision log, "Phase 18") | Recording the passes in parallel; loading assets in the background; GPU and memory work: a saved pipeline cache, compressed textures (BC7 and ASTC through KTX2), quantised vertices, aliased render targets, optional dynamic resolution |
| **19 Graphics** (19.1 cascaded shadow maps and soft shadows, 19.2 bloom, 19.3 particles, 19.4 ambient occlusion, 19.5 reflections, 19.6 depth of field, 19.7 fog, 19.8 colour grading and vignette, 19.9 spot lights, 19.10 light probes, 19.11 temporal anti-aliasing, 19.12 motion blur, 19.12b velocity for every object and particles after the temporal filter, 19.13 global illumination in screen space (with the probes counted once) done: see the decision log, "Phase 19") | Cascaded shadow maps for the sun, bloom, SSAO, screen-space reflections, **depth of field** (a blur by distance from a focus, from the depth image of the ambient occlusion), particles (simulated on the CPU, drawn instanced). Each is a setting and a pass, so it shows in the profile |
| **19b Look, lights, global illumination and temporal effects** (decided 2026-11-27, before the benchmark; in this order) | **19.7 fog** (distance and height fog, a part of the scene like the ambient light), **19.8 colour grading and vignette** (a post-process before the tone curve: exposure aside, contrast, saturation, tint, and the darkening of the screen's edge), **19.9 spot lights** (a cone with an angle and a falloff, in the same tiles as the point lights), **19.10 light probes** (**done**: a grid of ambient-cube probes filled by capturing the scene from the CPU with `Engine::bakeLightProbes`, sampled in the mesh shader: coloured indirect light that varies through the scene), **19.11 temporal anti-aliasing** (**done**: a jittered projection and a history image, with the camera's movement worked out from the depth image, no velocity for each object: also steadies the sampling of the ambient occlusion and the reflections), **19.12 motion blur** (**done**: from the camera's movement, the same reprojection as the temporal filter), **19.13 screen-space global illumination** (**done**: one diffuse bounce from the picture of the last frame, found by rays through the depth image and accumulated over frames along the velocity). Each is a setting or a part and a pass |
| **20 Benchmark** (`games/bench`; plan, how to run and the findings in [docs/benchmark.md](benchmark.md); 20.1 skeleton done) | A deterministic run (fixed seed, fixed step, a camera on a path): scenes for physics (an avalanche of rigid bodies), geometry and lighting (a city with hundreds of lights), queries (raycasts and characters), fill rate (transparency, big textures, particles) and all of them at once; a score as a weighted geometric mean; and a stress ramp that adds load until a frame passes 33 ms and reports where it broke |

**After the benchmark (decided 2026-11-27; phase 21, not before phase 20):** the rest of the graphics features, in no fixed order: **volumetric fog** (sun shafts by marching the cascaded shadow maps, at half size, after temporal anti-aliasing so that its noise is cleaned; lamps and spot lights give a glow but no shafts without shadow maps of their own), **shadows for point and spot lights**, **FXAA**, **order-independent transparency**, **reflection probes and per-pixel material in the reflections** (roughness blur, textures of roughness and metal), **decals**, **lit and soft particles**, **level of detail**, and **skeletal animation**.

Not decided yet, and not in the numbers above: joints and convex or mesh colliders (which would make the benchmark harder).

## Low priority
- **Phase 13:** a second real backend (Metal on this Mac, maybe DX12), and with it the shader-language decision.
  Hardware ray tracing would go through Metal on this machine (MoltenVK does not expose it).
- **Phase 14:** ray tracing (a CPU ray tracer for stills first, then a compute version), hot reload of scenes and scripts,
  a scene writer, an editor as a separate tool. (Culling and instancing moved to phase 17.)

## Alongside the phases
- **Tracked goal, low priority (decided 2026-11-26): a green Windows build.** Nobody has built Lens on Windows yet. When it is picked up: build with MSVC and the Vulkan SDK, run the tests, and check `CheckExports.cmake`
  with `dumpbin`. The CI workflow that was meant to show what is missing was removed on 2026-11-27 (see the decision log); a new one can be written when there is something to run it for. Until then Windows is not a supported platform.
- **TODO: window modes and macOS full screen** (works, to be polished; found while measuring, see the end of `docs/poc-decisions.md`):
  - Full screen and borderless always use the primary monitor; they should use the monitor the window is on, and remember it.
  - Borderless is an ordinary window covering the screen, so macOS composites it: measured 560 fps (vsync off) and uneven frame times against 945 fps and flat frame times in
    native full screen. Say so in the docs for games, and consider making Fullscreen the default "full screen" choice in options menus on macOS.
  - Native full screen keeps clear of the notch (3024x1898 against the panel's 3024x1964): decide whether a game should be told the safe area.
  - Linux and Windows full screen and borderless are still unverified.
- API reference docs (a Doxygen config was left out on purpose in the audit). There is no versioning policy for the public headers by decision, and what is thread-safe is in `docs/threading.md`.
