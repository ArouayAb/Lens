# 13. Debugging, tools and testing

Lens has tools to see what the engine and your game are doing, and it is built to be tested without a window or a GPU.

## The developer tools

One master switch, `settings.developer.enabled`, turns on the visible tools: the **overlay**, the **list of the game's controls** (in the window title and the overlay), and the shapes you draw with
`engine->debug()`. Everything about them works only while `enabled` is true, so a released game carries no trace of them.

Turn them on:

```sh
./mygame --devtools                      # from the command line
```

```json
{ "settings": { "developer": { "enabled": true } } }      // in lens.json, or the settings file
```

### The overlay

A panel drawn over the game with a frame-time graph, the numbers below, memory and counters, and the controls. **`F3`** shows and hides it (`developer.overlayKey`; set it to `Key::Count` to give
the key to your game, and toggle `developer.overlay` from your own code). `developer.overlayScale` makes its text bigger or smaller.

The overlay has **pages**, and **`F4`** (`developer.overlayPageKey`, `Key::Count` for none) shows the next one. The top of the panel (version, frame rate, the frame-time graph) is on every page:

| Page | What it shows |
|---|---|
| 1 frame | the times of the stages, the GPU's times, draws and triangles, counts, memory, CPU load |
| 2 scopes | the profiler's scopes of the last frame as a tree (indented by depth, with a bar for each), then the hitches found. Needs `developer.profiler`, and says so when it is off. It lists the first 18 scopes of the frame, down to depth 2 and none under 0.01 ms, and says how many more there were; the saved trace has all of them |
| 3 gpu and passes | the GPU's time for each pass as a bar, and a table of what each pass drew: draws, triangles, and the entities it drew of those it looked at |
| 4 physics | rigid bodies, how many are awake and asleep, the fixed steps this frame and their time |
| 5 topics | every topic of the telemetry core that has been in a frame (`docs/telemetry.md`), by its label, with its latest figure and unit: the profiler's scopes, the statistics, and any topic that code registers, with no overlay code for it. It lists the first 24 and says how many more. The overlay reads the core only while this page is shown |

Frames that the profiler calls hitches get a white mark on the graph.

### Statistics

The numbers are plain data you can read from code, in tests, and in a headless engine: `engine->stats()` returns an `EngineStats` that is updated every frame. Collecting costs a little
(`developer.collectStats`, on by default) and works without `enabled`.

| Field | |
|---|---|
| `frame`, `fps` | frames completed; 1000 / average frame time |
| `frameTime` | `latest`, `average` (last 120 frames), `minimum`, `maximum`, `onePercentLow` (the slowest 1% of frames were at least this slow), all in milliseconds |
| `stages` | where the CPU spent the last frame: `events`, `entities` (your hooks), `acquire` (waiting for the GPU), `record` (preparing drawing), `present` (vsync waits here) |
| `gpuPasses[gpuPassCount]` | GPU time per named part of the frame (`"Frame"` is all of it), a couple of frames old; `gpuPassCount` is 0 when the GPU cannot take timestamps |
| `drawCalls`, `triangles` | in the last frame, by the Scene pass: what the camera sees |
| `passes[passCount]` | what each pass drew in the last frame (`Shadows`, `Scene`, `Tone mapping`; one that did not run is not in the list): `drawCalls`, `triangles`, `entitiesSeen` (with a mesh) and `entitiesDrawn`. Needs a window: a headless engine has no renderer |
| `entities`, `meshes`, `materials` | counts |
| `memory` | `gpuUsed`, `gpuBudget`, `meshBytes`, `textureBytes`, `process` (bytes) |
| `cpuLoad` | CPU time of the program per second of real time: 1.0 = one core fully busy |
| `allocations` | what the engine allocated in the frame: `counted` (false in a normal build: counting is a build option, see [docs/profiling.md](../profiling.md)), `allocations` and `bytes`. A profiler scope has the same, `allocations`, for what was allocated inside it |
| `physics` | the rigid-body simulation of the frame: `bodies`, `awakeBodies` (the others sleep), `steps` run in the frame, `stepMs`, the time they took together, and `threads`, how many threads the simulation used |

```cpp
const Lens::EngineStats& stats = engine->stats();                  // the reference stays valid and is updated until the engine is released
if (stats.frameTime.onePercentLow > 33.0) { /* hitches: find out why */ }
```

### The profiler: where the time of a frame went

`stats().stages` gives one number per stage. The **profiler** goes inside the stages: scoped timers that nest, listed for each frame. The engine times its own parts (events, actions, each fixed
update, the physics step, the entities' update, audio, and in a window the parts of drawing: lights, shadows, scene, tone mapping, canvas and overlay, present), and you time your own code:

```cpp
void Climber::onUpdate()
{
    LENS_PROFILE(profiler(), "Climber: find a handhold");     // the scope ends where the block ends
    // ...
}
```

Switch it on with `developer.profiler` (`--devtools` does not; it is its own setting, off by default, and works without `enabled`). Off, a scope costs one test. Read the last finished frame:

```cpp
const Lens::Profiler& profiler = engine->profiler();
for (size_t i = 0; i < profiler.scopeCount(); ++i) {
    const Lens::ProfileScopeRecord& scope = profiler.scopes()[i];   // in the order they began; depth 0 is not inside another
    // scope.name, scope.depth, scope.startMs (from the start of the frame), scope.durationMs
}
```

How to use these together, how to compare two runs and how much identical runs differ is in [docs/profiling.md](../profiling.md).

### The last frames, and the slow ones

While the profiler is on it also remembers the last frames, and keeps the scopes of the frames around a **hitch**, a frame much slower than the ones before it. That is how to find the one slow frame of a
long run, which an average hides:

```cpp
const Lens::Profiler& profiler = engine->profiler();
const Lens::FrameSample& last = profiler.historyAt(profiler.historyCount() - 1);   // oldest first; last.frameMs, last.stages, last.gpuMs, last.drawCalls, last.physics ...

for (size_t i = 0; i < profiler.hitchCount(); ++i) {
    const Lens::HitchCapture& hitch = profiler.hitchAt(i);                          // the frames around a slow one, oldest first
    const Lens::CapturedFrame& slow = hitch.frames[hitch.hitchIndex];               // slow.sample.frameMs; slow.scopes[0 .. slow.sample.scopeCount): what it did
}
```

* `developer.historyFrames` (60 to 36000, 600 by default) is how many frames the history keeps; a frame's sample is a few dozen bytes. `FrameSample::frameMs` is the time from the start of
  `beginFrame` to the end of `endFrame`, so your own code in between and the wait for vsync count.
* A hitch is a frame longer than `developer.hitchMs`. With 0 (the default) the engine decides: **twice the median of the last 120 frames, and at least 8 ms**, and none are found in the first 30
  frames, which are always slow. The median is used so that a few hitches do not raise what counts as normal.
* A capture holds up to 5 frames before the slow one, the slow one, and 5 after it with their scopes; a second hitch in those 5 joins the same capture. The last 16 captures are kept
  (`Profiler::maxHitches`).

### Recording a run and saving it

The history holds the last frames only. To keep **every** frame of a run, record it, and save it:

```sh
./mygame --profile-out runs/before --profile-warmup 60 --profile-frames 1800     # 60 frames to settle, then 1800 recorded, then quit and save
```

```cpp
engine->profiler().startRecording(60);        // from code: the same, with the profiler on (settings().developer.profiler)
// ... run ...
engine->profiler().save("runs/before");       // returns false, with Lens::lastError(), if nothing was recorded or a file cannot be written
```

It writes three files into the folder:

| File | What |
|---|---|
| `frames.csv` | one row for each frame: the time, the stages, the GPU time, draw calls, triangles, the physics, the number of scopes and whether it was a hitch. Open it in a spreadsheet. |
| `trace.json` | every scope of every frame in the Chrome trace format. Open it in <https://ui.perfetto.dev> (or `chrome://tracing`): a track for the CPU with a "Frame N" event holding its scopes, and a track for the GPU. The GPU's times are of frames a little behind and have no start of their own, so they are laid one after the other: how long, not when. |
| `summary.json` | the run in a few numbers: frame time (average, median, minimum, maximum, 1% and 0.1% lows, with the same rule as `stats()`) and the same as frames per second, the worst frame, the hitches, the average of each stage, the GPU time, draw calls, triangles, physics, peak memory, **every scope with its count, total, average per frame and maximum**, the engine version, the backend, the GPU and **all the settings**: what two runs need to be compared. |

`--profile-out` turns the profiler on by itself. The examples above write into `runs/`, which the repository's `.gitignore` leaves out: a profile belongs to one machine and one moment. A recording keeps at most `Profiler::maxRecordedFrames` (36000) frames, which is ten minutes at 60 frames per second, and then stops. Everything that is
recorded is kept in memory until it is saved (a few hundred bytes a frame, and 32 more for each scope), so save the run you want and not an hour of the game.

Names must be string literals (they are kept, not copied). A frame holds at most `Profiler::maxScopes` (4096) scopes; the rest are counted in `droppedScopes()`. A scope must end in the frame it began in.

To put the frame rate in the window title, set `developer.frameRateInTitle` (works without `enabled`).

A portable "GPU usage percent" does not exist in Vulkan; what Lens reports honestly is GPU time per pass and GPU memory use and budget.

### Drawing for the developer: `engine->debug()`

Lines, boxes and circles over the world, **for one frame**: call them every frame for as long as you want to see them. They are drawn with the camera's view, depth-tested against the scene (but
they hide nothing).

```cpp
Lens::DebugDraw& d = engine->debug();
if (d.enabled()) {                                              // skip work you only do for the drawing
    d.line(a, b, Lens::Color::yellow());
    d.sphere(enemy.position, 2.0f, Lens::Color::red());         // three circles: its field of view, this frame
    d.box(transform, {0.5f, 0.5f, 0.5f}, Lens::Color::green()); // centre, rotation, scale; halfExtents before scaling
    d.circle(center, radius, normal);                           // in the plane perpendicular to `normal`
    d.axes(transform, 1.0f);                                    // red X, green Y, blue Z
    d.boxBetween(low, high);                                    // a box that is not turned
    d.point(position, 0.1f);                                    // a small cross
}
```

They do nothing unless `developer.enabled` **and** `developer.debugDraw` are both true. Colours are sRGB. Shapes live for one frame, so they appear in what the window shows but **not** in a
`--screenshot`, which is made after the last frame.

The engine does not draw anything by itself with this (not even colliders). Drawing the colliders of the scene takes a few lines; this is the `drawColliders()` of the tutorial:

```cpp
void drawColliders(Lens::Engine& engine)
{
    Lens::DebugDraw& debug = engine.debug();
    if (!debug.enabled()) return;

    Lens::Scene& scene = engine.scene();
    scene.forEach([&](Lens::EntityId entity) {
        const Lens::Collider* collider = scene.component<Lens::Collider>(entity);
        if (collider == nullptr) return;

        const Lens::Transform world = scene.worldTransform(entity);
        const Lens::Color color = collider->trigger ? Lens::Color::yellow() : Lens::Color::green();
        const Lens::Vec3 centre = world.position + world.rotation * (collider->offset * world.scale);

        if (collider->shape == Lens::ColliderShape::Box) {
            Lens::Transform box = world;
            box.position = centre;
            debug.box(box, collider->size, color);
        } else if (collider->shape == Lens::ColliderShape::Sphere) {
            debug.sphere(centre, collider->size.x * std::max({world.scale.x, world.scale.y, world.scale.z}), color);
        }
    });
}
```

Call it every frame from `Game::onUpdate`.

### The list of controls

While the tools are enabled, the game's controls are added to the end of the window title and listed in the overlay. They come from your actions' descriptions; add others with
`engine->setControlHints({{"F5", "save settings"}})`.

## Running without a window

| You want | Do |
|---|---|
| a run with no window, then quit | `--headless --frames N` |
| a picture of the game | `--headless --frames N --screenshot out.png` (needs the Vulkan backend) |
| the same picture every run | add `--fixed-time 2.0`: `time()` is constant, so entities that pose themselves from `time()` draw identically |
| no graphics at all | `--backend null` |

Two small tools are built with Lens (`./build/lens_offscreen --scene a.json --time 2 --output out.png` renders a scene file without a window, and `./build/lens_inspect a.json` lists
what a scene file contains and needs no GPU).

## Logging

The engine logs what is worth knowing about afterwards (the device chosen, files loaded, settings applied, a caught error), **in debug builds only**. Example:

```
2026-11-26 20:04:38.411 [info] [t2832551] Engine 0.2.0 created: Vulkan backend, GPU "Apple M4 Pro", headless
2026-11-26 20:04:38.814 [info] [t2832551] Model loaded: games/collector/assets/models/coin.glb (1 parts)
```

Control it with environment variables, no code change:

| Variable | Meaning | Default |
|---|---|---|
| `LENS_LOG` | level of the file: `trace`, `debug`, `info`, `warn`, `error`, `off` | `debug` |
| `LENS_LOG_FILE` | path of the log file; `off` for no file | `lens.log` in the user's log folder (`~/Library/Logs/Lens` on macOS, `$XDG_STATE_HOME/lens` or `~/.local/state/lens` on Linux, `%LOCALAPPDATA%\Lens\logs` on Windows) |
| `LENS_LOG_CONSOLE` | level of the console (standard error) | `warn` |

The file rotates (8 MB, three files). A release build has no logging at all, but messages the player must see (a missing Vulkan driver, a damaged settings file) are still written to standard error.
The `LENS_LOG` macro is for Lens' own code; for your game, use your own logging or `std::clog`.

When something goes wrong, **ask `Lens::lastError()` first**: it names the file and the problem. In debug builds also look at the log.

## Finding problems

| Symptom | Where to look |
|---|---|
| A call returned `false`/`nullptr`/an invalid handle | `Lens::lastError()` |
| A scene file will not load | the message names the file and the problem; `lens_inspect file.json` |
| The program stops with a message about a call and a thread | you called into Lens from another thread: see [chapter 2](02-concepts.md#threads) |
| Something is missing from the picture | wrong triangle winding (the back is not drawn), no active camera, a material with `alphaMode: mask/blend`, the entity is outside the camera's `near`/`far` |
| Collisions do not happen | draw the colliders (see above); check layers and masks; a trigger blocks nothing; `move` needs a sphere or capsule |
| Physics body does nothing | it needs a `Collider` as well as a `RigidBody`; a dynamic body must not have a parent |
| No sound | `audio().hasOutput()`; the master volume and `muted`; a streamed sound's file must stay where it is |
| Slow | `--devtools`, look at `stages` and `frameTime.onePercentLow`, and the draw call and triangle counts |
| Memory errors | build Lens with the `sanitize` preset and run your game against it |

## Testing your game

Lens is built to be tested without a window, a GPU or a sound card. Create an engine with the **null backend** and no window, and drive it a frame at a time:

```cpp
#include <lens/lens.hpp>
#include <cassert>

class Counter final : public Lens::Entity {
public:
    void onUpdate() override { ++updates; }
    int updates{0};
};
LENS_ENTITY(Counter);

int main()
{
    Lens::EngineConfig config;
    config.headless = true;                                   // no window, no input
    config.device.backend = Lens::Backend::Null;              // no GPU: draws nothing, but everything else is real
    config.clock.fixed = true;                                // time() is constant: every run is the same
    auto engine = Lens::Engine::create(config);

    Counter& counter = engine->scene().spawn<Counter>("Counter");
    for (int frame = 0; frame < 10; ++frame) {
        if (!engine->beginFrame()) break;
        engine->endFrame();
    }
    assert(counter.updates == 10);                            // the object is the entity's own: read its state directly
    return 0;
}
```

* **Scene, entities, assets, physics, input, actions, audio (without a device) and settings all work** on the null backend, so you can test gameplay: spawn things, step frames, ask the physics.
* **Press keys without a keyboard** with the input sink: `engine->inputSink().keyEvent(Lens::Key::W, true);` then `beginFrame()`. Actions react to it like to the real thing. (`gamepadAxisEvent`
  takes the raw stick position, before the dead zone.)
* **Time:** with `clock.fixed`, `time()` is constant, so code that poses things from `time()` is reproducible. But `deltaTime()` is still the **real** time between frames (0 on the first frame), and the
  fixed steps (physics, `onFixedUpdate`) are paid for with that real time. Frames in a tight test loop take microseconds, so physics hardly advances per frame: loop until the condition you wait for holds
  (with a limit on the number of frames or on the real time), instead of counting frames.
* **Pictures:** with the Vulkan backend and `headless`, `renderToImage` gives you pixels. Compare against a golden picture with a tolerance; Lens does this for its own demo scene.
* **Keep your rules in plain C++** that does not include Lens types at all, and unit-test them with numbers (Collector's `logic/` does this: its tests need nothing but the math headers).
* Run tests with sanitizers on. A crash in an entity hook is a crash in your game.

Lens' own tests are a good reference: `tests/api/*.test.cpp` are written *as a user would write them* (only public headers and the shared library), one file per part of the API, and
`games/collector/tests/` tests a whole game. The layers (unit, integration, api, e2e) are described in `docs/testing.md`.
