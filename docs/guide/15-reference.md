# 15. Reference and troubleshooting

A cheat sheet for when you know what you want and need the name. The headers in `include/lens/` have the full comments for every function.

## The headers

| Header | Defines |
|---|---|
| `lens/lens.hpp` | includes everything below |
| `Api.hpp` | `LENS_API`, `Lens::version()`, `Lens::lastError()` |
| `Application.hpp` | `runApplication(argc, argv, defaultProject)` |
| `Engine.hpp` | `Engine`, `EngineConfig` (`WindowConfig`, `DeviceConfig`, `ClockConfig`, `AudioConfig`), `Backend`, `ControlHint`, `createEngine` |
| `Game.hpp` | `Game`, `GameInfo`, `LENS_GAME`, `registerGameType` |
| `Entity.hpp` | `Entity`, `Properties`, `LENS_ENTITY`, `registerEntityType` |
| `Scene.hpp` | `Scene`, `EntityRef` |
| `Components.hpp` | `Transform`, `MeshRenderer`, `CameraSettings`, `DirectionalLight`, `PointLight`, `Collider`, `RigidBody`, `AudioSource`, `ComponentKind` |
| `Handles.hpp` | `EntityId`, `NullEntityId`, `Handle<>`, `MeshHandle`, `TextureHandle`, `MaterialHandle`, `ModelHandle`, `EnvironmentHandle`, `FontHandle`, `ActionHandle`, `SoundHandle`, `Voice` |
| `Assets.hpp` | `Assets`, `MaterialDesc`, `SkyDesc`, `TextureOptions`, `SoundOptions`, `ModelPart`, `ColorSpace`, `AlphaMode`, `TextureFilter`, `TextureWrap` |
| `Input.hpp` | `Input`, `InputSink`, `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis` |
| `Actions.hpp` | `Actions`, `ActionKind`, `InputSource`, `MouseAxis` |
| `Physics.hpp` | `Physics`, `Ray`, `RayHit`, `MoveResult` |
| `Audio.hpp` | `Audio`, `PlayOptions`, `MusicOptions`, `AudioBus` |
| `Canvas.hpp` | `Canvas`, `TextStyle`, `TextAlign` |
| `DebugDraw.hpp` | `DebugDraw` |
| `Window.hpp` | `Window`, `WindowMode` |
| `Settings.hpp` | `EngineSettings` and its sections, `Capabilities`, `ApplyResult`, `loadSettings`, `saveSettings`, the `next...` helpers |
| `Stats.hpp` | `EngineStats` and friends |
| `Ptr.hpp`, `Error.hpp` | `Ptr<T>`, `Lens::Error` |
| `core/*.hpp` | `Vec2/3/4`, `Angle`, `Color`, `Quat`, `Mat4`, `Rect`/`Size`, `makeCube`/`makeSphere`/`makeCheckerboard`, `MeshData`, `Vertex`, `ImageData` |

Free functions that the library exports (the only ones): `createEngine`, `runApplication`, `registerEntityType`, `registerGameType`, `version`, `lastError`, `loadSettings`, `saveSettings`.
Everything else is reached through the abstract interfaces.

## Where do I find...

| I want to... | Start at |
|---|---|
| move an entity | `transform().position` (Entity) or `scene.transform(id)` |
| find an entity | `scene.find("Name")`, `scene.forEach(...)` |
| remove an entity | `destroy()` / `scene.destroyLater(id)` (in hooks); `scene.destroy(id)` outside |
| react to a key | `input().wasPressed(Key::X)`, or better an **action** |
| let the player rebind keys | `actions.define(...)`, `startRebind` |
| load a picture as a material | `assets.loadMaterial(path, name)` |
| load a 3D model | `assets.loadModel(path)` then `scene.instantiate(assets, model, transform)` |
| load without a hitch | `assets.loadModelAsync(path)`, then `loadState(request)`, `takeModel(request)`, `release(request)` (also `loadTextureAsync`, `loadEnvironmentAsync`) |
| play a sound | `audio.play(sound)`, `audio.playAt(sound, position)`, `audio.playMusic(sound)` |
| show a score | `canvas.text(position, "Score 3", {.size = 28})` every frame |
| stop a character at walls | `physics.move(entity, motion, &result)` with a sphere or capsule collider |
| know what is under the mouse | `physics.screenRay(mouse / window->contentScale(), &ray)` then `raycast` |
| make a crate fall | `Collider` + `RigidBody{.type = Dynamic}` |
| detect "player entered a zone" | trigger `Collider` + `onTriggerEnter` |
| change graphics options | `engine->settings()` → edit → `applySettings` → `saveSettings` |
| take a screenshot | `--screenshot file.png`, or `engine->renderToFile(size, path)` |
| draw a debug line | `engine->debug().line(a, b)` with `--devtools` |
| see the frame time | `--devtools` overlay, or `engine->stats()` |

## Scene file keys

```
top level:   "ambient": [r,g,b], "fog": {color, density, start, heightFalloff}
             "environment": { "sky": {zenith, horizon, ground, sunDirection, sunGlow, sunGlowStrength, intensity} } | { "file": "sky.hdr", "intensity": 1 }
             "materials": [ {name, image, baseColor, metallic, roughness, metallicRoughness, normal, normalScale, occlusion, occlusionStrength,
                             emissive, emissiveImage, alphaMode, alphaCutoff, doubleSided, mipmaps, filter, wrap, anisotropy} ]
             "sounds":    [ {name, file, stream} ]
             "models":    [ {file, name, transform} ]
             "entities":  [ ...see below... ]

entity:      name, parent, transform {position, rotation (degrees), scale}, mesh, material,
             camera {fov (degrees), near, far, active}, light {direction, color, intensity}, pointLight {color, intensity, radius}, spotLight {color, intensity, radius, innerAngle, outerAngle}, lightProbeVolume {size, count[3], intensity},
             collider {shape, size, offset, trigger, layer, mask}, rigidBody {type, mass, friction, restitution, linearDamping, angularDamping,
             gravityScale, lockRotation, continuous}, audioSource {sound, volume, pitch, loop, playOnStart, spatial, bus, minDistance, maxDistance},
             particleEmitter {emitting, rate, duration, maxParticles, lifetime, speed, spread, acceleration, drag, size, colorStart, colorEnd, blend, seed},
             type (an Entity class) and any other key = a setting for it (number, text, [x, y, z])
```

Built-in names: mesh `cube`; materials `white`, `checker`.

## Project file keys (`lens.json`)

`title`, `startupScene`, `settingsFile`, `window { resizable }`, `device { backend, validation }`, `settings { ...settings file format... }`. Any other key is an error.

## Settings file keys

```
graphics:   vsync (off | on | low-latency), windowMode (windowed | borderless | fullscreen), windowSize [w, h], anisotropy, msaa, exposure,
            toneMapper (aces | reinhard | neutral | linear), hdr, shadows (off | low | medium | high), contrast, saturation, warmth, vignette, vignetteRadius, ssgi, ssgiRadius, ssgiIntensity, motionBlur, motionBlurStrength, taa, taaHistory, dof, dofFocusDistance, dofAperture, dofMaxBlur, ssr, ssrDistance, ssrIntensity, ssao, ssaoRadius, ssaoIntensity, bloom, bloomIntensity, shadowCascades, textureMipSkip, lodPixelError, shadowDistance, shadowSoftness, environment, culling, instancing, lightCulling
input:      mouseSensitivity, invertY, gamepadDeadZone, bindings { action: ["key:J", "pad:B", "padaxis:LeftX+"] }
physics:    stepsPerSecond, timeScale, maxBodies
audio:      master, music, effects, muted
performance: threads
developer:  enabled, collectStats, profiler, historyFrames, hitchMs, overlay, debugDraw, frameRateInTitle, overlayKey, overlayPageKey, overlayScale
```

## Command line

`--project FILE` · `--headless` · `--backend auto|vulkan|null` · `--frames N` · `--settings FILE` · `--msaa N` · `--devtools` · `--screenshot FILE` · `--profile-out DIR` · `--profile-frames N` · `--profile-warmup N` · `--fixed-time S` · `--help`.

## Limits and defaults

| | |
|---|---|
| Point lights drawn | 16 (nearest to the camera) |
| Directional lights used | the first one |
| Shadow map | off, 1024, 2048 (default), 4096 pixels across, shared by up to 4 cascades (3 by default) |
| Voices | 64 at once |
| Sound in memory | 128 MB decoded; longer: stream |
| Rigid bodies | 4096 |
| Canvas things per frame | 4096; text height 4 to 256 |
| Gamepads | 4 |
| Fixed steps | 60 a second by default (10 to 480); at most 8 per frame |
| Physics time scale | 0 to 10 |
| Gravity | (0, -9.81, 0) m/s² |
| Volume | 0 to 4 per voice; 0 to 1 per bus and master |
| Pitch | 0.1 to 4 |
| Mouse sensitivity | 0.05 to 20 |
| Gamepad dead zone | 0 to 0.9 (default 0.15) |
| Exposure | -8 to 8 stops |

## Glossary

| Word | Meaning |
|---|---|
| **Entity (scene)** | an id with a name, a Transform and optional parts |
| **Entity (class)** | your `Lens::Entity` subclass: the behaviour of one scene entity |
| **Part / component** | plain data on an entity: `MeshRenderer`, `Collider`, ... |
| **Handle** | a small copyable reference to an engine-owned asset, with a generation |
| **Asset** | a mesh, texture, material, model, environment, font or sound |
| **Voice** | one sound playing now |
| **Bus** | a group of voices with its own volume: Effects or Music |
| **Action** | a named thing the player can do, with rebindable bindings |
| **Trigger** | a collider that blocks nothing but reports overlaps |
| **Kinematic** | a body moved by your code that pushes dynamic bodies |
| **Headless** | no window |
| **Backend** | the graphics API: Vulkan, or Null (draws nothing) |
| **HDR / tone mapping** | drawing with light brighter than 1, then mapping it to what the screen can show |
| **Linear vs sRGB** | light amounts vs the encoding of colours as you see them |
| **Stops** | steps of exposure; +1 doubles the light |

## Troubleshooting

### Build and start

| Problem | Cause and fix |
|---|---|
| `find_package(Lens)` fails | add `-DCMAKE_PREFIX_PATH=<install folder>` |
| `Library not loaded: @rpath/libvulkan.1.dylib` | the Vulkan loader is not found; run the Vulkan SDK's `setup-env.sh`, or `export DYLD_LIBRARY_PATH=$HOME/VulkanSDK/<version>/macOS/lib` |
| Empty window, a warning about Vulkan | no Vulkan driver (MoltenVK on macOS): `--backend auto` fell back to the null backend, which draws nothing. Check the SDK; `--backend vulkan` makes it an error (`No Vulkan compatible GPU found!`) |
| `Unknown entity type 'X'` | misspelt, or the file with `LENS_ENTITY(X)` is in a static library: put it in the `SOURCES` of `lens_add_game` or an `OBJECT` library |
| `Project file ... unknown key 'x'` | `lens.json` has a key that does not exist (typos are errors) |
| Compile errors about designated initializers or `<compare>` | set `CMAKE_CXX_STANDARD 20` |
| Warnings from the Vulkan layer about duplicate layers | two Vulkan SDK installs on the machine; they come from the loader, not from Lens |

### While running

| Problem | Cause and fix |
|---|---|
| Black window | no active camera (from code: `scene.setActiveCamera`); the camera looks away (it looks down **-Z**); the object is outside `near`/`far` |
| Object invisible from one side | triangle winding is clockwise (back faces are not drawn), or the material should be `doubleSided` |
| Everything dark or washed out | light colours are **linear**; convert hex colours with `toLinear()`; check `ambient`, sun `intensity` and an `environment` that may be too bright; `graphics.exposure` |
| Metal looks black | metals reflect their surroundings: give the scene an `environment` |
| A texture looks wrong | colour pictures are `Srgb`, data pictures (normal, roughness) are `Linear` |
| A released asset vanishes | released assets are not drawn: do not release what is still shown. A `--screenshot` is made after `Game::onShutdown` |
| Keyboard does nothing | the window needs focus; actions must be defined; in headless there is no input |
| Entity does not move | a `Transform&` was kept across frames; `transform()` services only work from `onStart` on |
| `onTriggerEnter` never fires | one collider must be a trigger; both must be in groups the other looks at; at least one of the entities needs an `Entity` object |
| Character passes through a wall | `move` needs a sphere or capsule collider on the character, the wall's `layer` must be in the character's `mask`, and the wall must not be a trigger |
| Crate does nothing | a `RigidBody` needs a `Collider`; a dynamic body must not have a parent; physics runs in fixed steps (`physics.timeScale` may be 0) |
| Sound is silent | `hasOutput()` false (no device, or headless); `audio.muted`; a streamed sound's file moved; a spatial sound outside `maxDistance` |
| A call from another thread stops the program (debug) | everything must be called from the thread that made the engine |
| Settings are not remembered | call `saveSettings()`; a headless run neither reads nor writes the player's file |

### When all else fails

1. Read `Lens::lastError()` right after the failure.
2. Run with `--devtools`, and in a **debug** build look at the log (`~/Library/Logs/Lens/lens.log` on macOS; `LENS_LOG=debug`).
3. Reduce it: `./build/lens_inspect scene.json` for a scene; a `--headless --backend null --frames 1` run for game logic.
4. Build Lens with the sanitize preset and run your game against it.
5. Read the header: every function in `include/lens/*.hpp` is commented, and `docs/*.md` explain why things are as they are.

## Not in Lens yet

Joints, mesh colliders, audio effects, Doppler, text input, touch input, custom shaders and materials, bloom and ambient occlusion, a scene writer, hot reload, an editor, a second graphics
backend, and a verified Linux or Windows build. See the [roadmap](../roadmap.md) for what is planned.
