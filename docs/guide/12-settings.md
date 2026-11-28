# 12. Settings

**Settings** are what a *player* may change while playing and what a game wants to show in an options menu, save and restore: window mode, vsync, anti-aliasing, volumes, mouse sensitivity, the
physics rate. The engine provides the mechanism (applying a change, limiting it to what the machine supports, saving and loading); **your game decides** when and how: which keys or menu items.

(What is chosen only once, when the engine is made, is `EngineConfig` instead: the window title, the backend, headless, the clock. See [chapter 3](03-projects-and-building.md#writing-your-own-main).)

## Reading, changing, applying

```cpp
Lens::EngineSettings settings = engine->settings();          // a copy of what is in force
settings.graphics.msaa = 4;
settings.graphics.vsync = Lens::nextVsyncMode(engine->capabilities(), settings.graphics.vsync);   // cycle through what the machine offers
Lens::ApplyResult result = engine->applySettings(settings);

if (!result.applied) { /* something went wrong: Lens::lastError() */ }
if (result.adjusted) { /* a value was changed to fit the machine; engine->settings() shows what is really in force */ }
```

* `engine->settings()` is what is **in force**. After `applySettings`, read it again to see what you really got.
* **Invalid values are limited, never an error**: the engine clamps to what the machine supports and returns `adjusted = true`.
* Settings are applied at the next frame, or at once where possible.

## The sections

`EngineSettings` has five sections. Defaults are in brackets.

### `graphics`

| Field | Meaning |
|---|---|
| `vsync` | `Off` (frames shown as soon as drawn: fastest, may tear), `On` (waits for the display) [default], `LowLatency` (syncs, but shows the newest finished frame) |
| `windowMode` | `Windowed` [default], `Borderless` (an undecorated window covering the screen at native resolution), `Fullscreen` |
| `windowSize` | the size of the window when windowed [1280 x 720] |
| `anisotropy` | ceiling for anisotropic filtering of every texture [16]; 1 turns it off |
| `msaa` | anti-aliasing samples: 1 (off) [default], 2, 4, 8 |
| `exposure` | brightness in stops, -8 to 8 [0] |
| `toneMapper` | `Aces` [default], `Reinhard`, `Neutral`, `Linear` |
| `hdr` | draw in HDR [on] |
| `shadows` | `Off`, `Low`, `Medium` [default], `High`: the size of the sun's shadow map (1024, 2048, 4096 pixels across) |
| `contrast` | contrast around the middle grey, after the tone curve [1], 0.5 to 2: above 1 pushes light and dark apart |
| `saturation` | [1], 0 (black and white) to 2 (twice as vivid) |
| `warmth` | [0], -1 (cool, blue) to 1 (warm, orange) |
| `vignette` | how dark the corners get [0], 0 to 1 |
| `vignetteRadius` | how far from the middle the vignette starts [0.5]: 0 the middle, 1 the corners |
| `ssgi` | global illumination in screen space [off]: light bounces off what is on the screen onto other things on it, one bounce: a red wall tints the floor next to it, a lamp lights the corner behind it. Rays from every pixel find what is near in the depth image and take its light from the picture of the last frame, filtered over frames, so it takes a few frames to settle. Added to the diffuse light (metals take none); it only knows what is on the screen. Shares the depth pass with `ssao`, with the velocity written as well |
| `ssgiRadius` | how far a ray looks, in metres [2], 0.5 to 10 |
| `ssgiIntensity` | how much of the light found is added [1], 0 to 4 |
| `motionBlur` | motion blur [off]: when the camera moves or turns the picture is smeared along the movement, the near things more than the far. Things that move by themselves blur too (glass and particles take the blur of what is behind them); comes after the depth of field; shares the depth pass with `ssao`, with the velocity written as well |
| `motionBlurStrength` | how much of each frame's movement is blurred [0.5], 0.05 to 1: 0.5 is a shutter open for half the frame (film), 1 the whole frame. The blur is at most 24 pixels long |
| `taa` | temporal anti-aliasing [off]: every frame is drawn shifted by a fraction of a pixel and the frames are blended, so edges and thin things are smooth and the grain of `ssao` and `ssr` settles. Works with `msaa` (both for the cleanest edges). Shares the depth pass with `ssao`, with the velocity of every thing written as well, so moving things do not trail. Glass is blended in the picture (it has no velocity); particles are drawn over the result, after it |
| `taaHistory` | how much of the earlier frames stays [0.9], 0.5 to 0.98: less follows quickly, more is smoother with more trail |
| `dof` | depth of field [off]: what is at `dofFocusDistance` is sharp and what is nearer or farther is blurred, as through a lens (a model of one: the blur grows with the distance from the focus as a share of the thing's own distance). Shares the depth pass with `ssao` and `ssr`. Glass and cut-outs are not in the depth, so they blur as what is behind them; the glow and the reflections are added after the blur and are not blurred |
| `dofFocusDistance` | the distance in focus, in metres [10], 0.1 to 1000 |
| `dofAperture` | the opening as an f-number [2.8], 1 to 22: small blurs a lot, large hardly at all |
| `dofMaxBlur` | the most a thing is blurred, in pixels [12], 1 to 32 |
| `ssr` | reflections in screen space [off]: a metal or a smooth surface shows what the picture itself has in the direction of the mirror (a wall in a polished floor). It can only show what is on the screen: what is off the edge, behind the thing or behind the camera fades out, and the sky is reflected by the lighting already. How much a surface reflects comes from its material: metallic, and smoothness (a rough plain one reflects nothing). Shares the depth pass with `ssao` |
| `ssrDistance` | how far a ray goes, in metres [20], 1 to 200 |
| `ssrIntensity` | how strong the reflections are [1], 0 to 2 |
| `ssao` | ambient occlusion [off]: the ambient light is dimmer in creases and corners and under things, where less sky can reach (a wall meeting the floor, under a crate). Costs a depth pass and two full-screen passes. It darkens ambient light only (the sky's and the ambient colour), not the sun's or lamps' light |
| `ssaoRadius` | how far from a point, in metres, things can hide it [0.5], 0.05 to 5: bigger shows wider dark patches |
| `ssaoIntensity` | how dark it is [1], 0 to 4: more is darker, 0 is none |
| `bloom` | light that is brighter than white glows [off]: a lamp, the sun on a shiny surface or a bright sky get a soft halo, as in a camera. Needs `hdr` (without it nothing is brighter than white) |
| `bloomIntensity` | how much of the glow is added, 0 to 2 [0.2]: 0.2 is a hint, 1 is the glow as bright as the light it comes from |
| `shadowCascades` | how many slices the sun's shadow cuts the camera's view into, 1 to 4 [3]: each slice has a part of the shadow map (a quarter of it, with two or more), so near things, which are small, get many pixels for each metre and far things fewer. More cascades are sharper near the camera and cost a draw for each mesh in each |
| `textureMipSkip` | how many of the biggest mip levels of the pictures loaded from files from now on are left out [0], 0 to 3: 1 loads them at half the width and height (a quarter of the memory), 2 a quarter of it (a sixteenth), 3 an eighth. Textures already loaded keep their size; pictures the game makes with `createTexture` are never reduced. See "Compressed textures" in `docs/assets.md` for the other way to save memory |
| `lodPixelError` | a mesh that has coarser versions (`MeshData::lods`, or the `.lods` file `lens_meshlod` makes beside a model) is drawn with the coarsest one whose difference from the full mesh covers no more than this many pixels of the picture [1], 0 to 16; 0 switches levels of detail off. The sun's shadows use twice the error, since a shadow is seen blurred. See "Levels of detail" in `docs/assets.md` |
| `shadowSoftness` | how soft the sun's shadow edges are [1]: the size of the sun in the sky in degrees (the real one is 0.53), 0 to 10. The edge is sharp where the thing that casts a shadow touches what it falls on and wider the higher it is above it (the shadow of a tree is sharp at its foot and blurred at its top). 0 is the sharpest the shadow map can give |
| `shadowDistance` | how far in front of the camera the sun's shadows reach, in metres [100] (no further than the camera's far plane). Beyond it everything is lit |
| `environment` | use scenes' sky [on] |
| `culling` | leave out what the camera cannot see [on]: an object entirely outside the view is not given to the GPU, and a shadow that cannot fall on anything in view is not drawn. The picture is identical (a test compares them pixel for pixel); off is for comparing, and costs a draw call for everything outside |
| `lightCulling` | each part of the picture only checks the point lights that reach it [on]: the picture is cut in 16 by 9 tiles, each with a list of up to 32 lights (the nearest to the camera first). The picture is identical when no more than 32 lights share a tile (a test compares them); off, every tile lists the 32 nearest lights and every pixel checks them all, for comparing |
| `instancing` | draw the objects that share a mesh and a material in one call [on]: a thousand identical cubes are one draw call, with a matrix for each. Glass (blended) is still drawn one by one, farthest first. The picture is identical (a test compares them pixel for pixel); off draws a call for each object, for comparing |

On macOS, `Fullscreen` is the system's own full screen (the green button), which keeps the native resolution.

### `input`

| Field | Meaning |
|---|---|
| `mouseSensitivity` | multiplies mouse movement bound to an action [1], 0.05 to 20 |
| `invertY` | flips vertical mouse movement [false] |
| `gamepadDeadZone` | how far a stick must move before it counts [0.15], 0 to 0.9 |

(Key bindings are not here: they are the *actions*, saved in the same file. See [chapter 8](08-input.md).)

### `physics`

| Field | Meaning |
|---|---|
| `stepsPerSecond` | fixed physics rate [60], 10 to 480 |
| `maxBodies` | how many rigid bodies the simulation holds [4096], 16 to 50,000 (4 KB of working memory each). One beyond it gets no body, and a warning says so. Changing it while the game runs makes the simulation again: bodies are made again where they are, speeds are lost |
| `timeScale` | speed of physics and fixed updates against real time [1], 0 to 10 (0 pauses; 0.25 is slow motion) |

### `performance`

| Field | Meaning |
|---|---|
| `threads` | how many threads get a frame done [0], from 0 to 64. **0 lets the engine choose** (the machine's fast cores where it has fast and slow ones, otherwise all its hardware threads); **1 is the engine's own thread alone** (nothing runs in parallel: the same results, all in one place, for debugging and for measuring); 2 and more is the engine's thread and that many minus one workers. A machine is not given more than it has. Takes effect at the next frame. Today the workers run the physics simulation (on a scene with thousands of bodies the step is about 3 to 4 times faster); they never run your code (see [docs/threading.md](../threading.md)). |

### `audio`

`master`, `music`, `effects` (0 to 1 each, [1]) and `muted` [false]. See [chapter 10](10-audio.md#buses-and-volumes).

### `developer`

| Field | Meaning |
|---|---|
| `enabled` | master switch for the visible tools [false] |
| `collectStats` | measure frame times, memory and so on [true]. Works without `enabled`. |
| `profiler` | record scoped timers, the parts of a frame, and the history of the last frames (see `Engine::profiler`) [false]. Works without `enabled`. |
| `historyFrames` | how many frames the profiler's history keeps, from 60 to 36000 [600] |
| `hitchMs` | a frame longer than this is a hitch; 0 decides from the recent frames: twice their median, at least 8 ms [0] |
| `overlay` | show the overlay panel while `enabled` [true] |
| `debugDraw` | show what you draw with `engine->debug()` while `enabled` [true] |
| `frameRateInTitle` | show frame time and fps in the window title, once a second [false]. Works without `enabled`. |
| `overlayKey` | key that shows/hides the overlay while `enabled` [F3]; set to `Key::Count` to give the key to your game |
| `overlayPageKey` | key that shows the next page of the overlay (frame, scopes, gpu and passes, physics, topics) [F4]; `Key::Count` for none |
| `overlayScale` | text size of the overlay, relative to default [1] |

## Capabilities: offer only valid choices

`engine->capabilities()` says what this machine supports, so an options menu never offers something that will not work:

```cpp
const Lens::Capabilities& caps = engine->capabilities();
caps.supports(Lens::VsyncMode::LowLatency);     // vsync modes
caps.supports(Lens::WindowMode::Fullscreen);    // window modes (none without a window)
caps.supportsMsaa(8);                           // 1, 2, 4 or 8
caps.maxAnisotropy;                             // usually 16
```

There are also helpers that cycle through only the valid choices, for an "option" button: `nextVsyncMode(caps, current)`, `nextWindowMode(caps, current)`, `nextMsaaSamples(caps, current)`,
`nextToneMapper(current)` and `nextShadowQuality(current)`.

## The settings file

A settings file is plain JSON:

```json
{
  "graphics":  { "vsync": "low-latency", "windowMode": "borderless", "windowSize": [1920, 1080], "msaa": 4, "shadows": "high", "toneMapper": "aces", "exposure": 0.5 },
  "input":     { "mouseSensitivity": 1.2, "invertY": false, "gamepadDeadZone": 0.2, "bindings": { "jump": ["key:J"] } },
  "physics":   { "stepsPerSecond": 120, "timeScale": 1 },
  "audio":     { "master": 0.8, "music": 0.6, "effects": 1, "muted": false },
  "performance": { "threads": 0 },
  "developer": { "enabled": false, "overlayKey": "F3" }
}
```

(A file the engine writes also has `"version": 1`, and writes every key, in alphabetical order, with the enumerations as names and `windowSize` as `[width, height]`.)

* **Every key is optional.** What a file leaves out keeps its value, so old files keep working when new settings are added.
* **Keys the engine does not know are ignored; values that do not fit are limited**, not rejected.
* Enumerations are written as lower-case names: `"off" | "on" | "low-latency"`, `"windowed" | "borderless" | "fullscreen"`, `"aces" | "reinhard" | "neutral" | "linear"`, `"off" | "low" | "medium" | "high"`.
* The same format is used in the `"settings"` key of `lens.json` (the game's defaults).

### Who reads and writes it

In a game run by `runApplication`, the engine **owns the player's settings file**: it reads it at start (on top of the project's `"settings"`), and you save it when the player changes things:

```cpp
engine->applySettings(settings);
engine->saveSettings();                      // writes the settings in force to the file; false (and lastError) if there is no file or it cannot be written
// later:
Lens::ApplyResult r = engine->loadSettings();   // reads the file and applies it
engine->settingsFile();                      // the path, or "" if none
```

The file is in the user's settings folder, named after the game's title (see [chapter 3](03-projects-and-building.md#how-settings-from-different-places-combine)); `--settings FILE` chooses another.
A headless run neither reads nor writes the player's file unless named.

With your own `main`, set `EngineConfig::settingsFile` to a path you choose (a file that cannot be read is ignored, with a note on `std::clog`), or use the free functions, which do not need an engine:

```cpp
Lens::EngineSettings settings;
if (!Lens::loadSettings("my_settings.json", &settings)) { /* lastError(): cannot read it, or invalid JSON */ }
Lens::saveSettings(settings, "my_settings.json");
```

`loadSettings` keeps the values in `*settings` for keys the file leaves out.

## A small options menu

```cpp
class OptionsKeys {
public:
    void update(Lens::Engine& engine)
    {
        Lens::EngineSettings s = engine.settings();
        const Lens::Input& in = engine.input();
        bool changed = false;
        if (in.wasPressed(Lens::Key::Num3)) { s.graphics.vsync = Lens::nextVsyncMode(engine.capabilities(), s.graphics.vsync); changed = true; }
        if (in.wasPressed(Lens::Key::Num7)) { s.graphics.msaa  = Lens::nextMsaaSamples(engine.capabilities(), s.graphics.msaa); changed = true; }
        if (in.wasPressed(Lens::Key::F5)) engine.saveSettings();
        if (in.wasPressed(Lens::Key::F9)) engine.loadSettings();
        if (changed) engine.applySettings(s);
    }
};
```

Collector's `game/SettingsKeys.cpp` is a full example (vsync, window mode, anisotropy, MSAA, shadows, HDR, sky, exposure, tone mapping, save and load on keys).
