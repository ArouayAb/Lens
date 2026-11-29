# Profiling: finding where the time goes, and telling whether a change helped

How to measure Lens, and how to compare two measurements. The tools themselves are described in [chapter 13 of the guide](guide/13-debugging-and-testing.md) (scoped timers, the overlay,
the history and hitches, recording a run); this page is how to use them together.

## The loop

1. **Record** a run of the program, with settings you can write down: `--profile-out DIR --profile-warmup N --profile-frames N`.
2. **Look**: the overlay (F3, then F4 for the pages) while it runs; `summary.json` for the numbers, `frames.csv` for every frame, `trace.json` in <https://ui.perfetto.dev> for the timeline.
3. **Change** one thing.
4. **Record again** with the same options, and **compare**: `lens_profile_compare before after`.

Profiles are saved wherever you say. The examples write into `runs/`, which git ignores: a profile belongs to one machine and one moment. Only baselines (below) are committed.

## Measure under the same conditions

Two runs are only comparable when the machine was in the same state, and **the machine's state moves more than you would think**. The same 1000-cube scene was recorded at **2.6 ms a frame and at 3.9 ms**, with
the CPU-side numbers identical (the record stage 0.26 ms both times) and the GPU time going from 1.7 to 2.5 ms for exactly the same drawing. The first slow set was recorded on battery; the second was recorded
**plugged in**, at a different time of the same afternoon. So the power source is not the whole story, and what the other cause was is not known: the machine had a load average of 7 to 13 (a window server
and a terminal drawing at the same time as the program), and a battery that was charging. Something the program does not control changes how fast the GPU clocks.

* **Do not trust a stored baseline across sessions.** Compare **in one session, one run of each after the other** (alternate: before, after, before, after), so that whatever moves the machine moves both.
* **The GPU time is the control.** When the two runs drew exactly the same (equal draw calls and triangles), nothing the program did can change the GPU's time, so if it moved, the machine did. `lens_profile_compare`
  says so in a note (and fails with `--strict-setup`): record both again.
* The CPU-side numbers (the scopes, the record stage, the physics step) were steady in both states, so a change to the code is best judged on them.
* Plug the machine in, close what uses the GPU or the CPU (a window that animates counts), and say which it was when you report numbers (`pmset -g batt` on macOS says the power source).
* Heavy scenes are not affected (100,000 cubes took 57 ms in both states): the GPU is at full speed for them anyway. A light scene is.

## The stress program

`lens_stress` (`examples/stress`) is a scene with its size on the command line, made for this: cubes in several materials around an arena, point lights that move, a sun with shadows, a sky,
and rigid bodies that fall into the arena. Everything that moves moves by the frame number and everything random comes from `--seed`, so two runs make the same scene.

```sh
build-release/lens_stress --cubes 5000 --lights 32 --bodies 600 \
    --profile-out runs/after --profile-warmup 300 --profile-frames 1500
```

| Option | |
|---|---|
| `--cubes N` | cubes standing around the arena (1000) |
| `--lights N` | moving point lights (16; the engine draws the 128 nearest the camera) |
| `--bodies N` | rigid bodies falling into the arena (200, at most 4000) |
| `--seed N` | the random numbers of the scene (1) |
| `--no-sky` | no sky |

Its project file (`examples/stress/lens.json`) fixes what a run starts from: a 1280x720 window, vsync off (so the frame time is the work, not the wait for the display), 4x anti-aliasing,
medium shadows, **Vulkan validation off** (the layers cost more than the engine does). **Measure with a release build** (`cmake --workflow --preset release`, then `build-release/lens_stress`):
a debug build has logging and checks that dominate.

It needs a window, because the renderer exists only with one: a headless run measures the entities and the physics but not the drawing. The window is shown for the length of the run.

## Comparing two runs

```sh
build-release/lens_profile_compare tools/baselines/phase15/stress-1k runs/after
```

Each argument is a `summary.json` or the folder that holds it. It prints a row for each number (frame time and its lows, the stages, the GPU, draw calls, triangles, physics, peak memory, and the
most expensive scopes), then notes about what differs between the runs (the GPU, the backend, the version, any setting, the length), then `ok` or `FAILED`.

* **Exit code:** 0 as good; **1** a gated number rose by more than the limit; 2 a usage error or a file that cannot be read; 3 the setup differs and `--strict-setup` was given.
* **Gated numbers** are the ones that can fail it: by default `frameMs.average` and `frameMs.median`, the two that repeat from run to run (`--gate NAME,NAME` for others, by their name in the table; the 1% low does not repeat, see below). The rest is shown,
  with "worse" and "better" beside a change over the limit, but never fails it.
* **The limit** is `--max-regress PERCENT` (10 by default), and a time that moved by less than `--min-change-ms` (0.05) is noise whatever its share is.
* A change of **settings, GPU or backend** is noted. The numbers of two such runs are not comparable, and you will see it. Settings under `developer` (the profiler is on, the overlay is shown) are not
  counted: they are not what is measured.

## How much two identical runs differ

This is why the limit is 10%, why runs are long, and why the default gate is the average and the median. On the machine the baselines were made on (an Apple M4 Pro, plugged in, in its fast state, a window of
1280x720, release build), `lens_stress` with 1000 cubes was recorded five times, with nothing changed:

| Run | Frames (after warm-up) | Average | Median | 1% low | GPU |
|---|---|---|---|---|---|
| short a | 600 (120) | 2.78 ms | 2.46 | 9.1 | 1.83 |
| short b | 600 (120) | 2.62 | 2.46 | 5.9 | 1.69 |
| c | 1500 (300) | 2.56 | 2.43 | 5.7 | 1.67 |
| d | 1500 (300) | 2.62 | 2.43 | 8.2 | 1.72 |
| e | 1500 (300) | 2.63 | 2.44 | 8.2 | 1.71 |

* The **median repeats best**: 2.43 to 2.46 ms in all five runs (within 1%). The **average varies by about 3%** in the long runs and 6% in the short ones, the GPU time by about 3%.
* The **1% low does not repeat**: 5.7, 8.2 and 8.2 ms for the three long runs, which is 40% apart. A few slow frames more or fewer in a run move it from the normal frames to the spikes (see below), so it
  is no good for telling whether a change helped: that is why it is not gated by default.
* The 5000-cube scene is the same: the average of three runs within 3% (5.73, 5.78, 5.91 ms), the median within 1% (5.57 to 5.60 ms).
* So **a change of more than about 5% on the average, or 2% on the median, is real**, and the default limit of 10% leaves room beyond that. Changes smaller than that need several runs of each side, or
  a number that the change should move (a scope, a stage, `drawCalls`) instead of the frame time.
* **The frames before the warm-up count are skipped**: do not record the start of a program. A warm-up of 120 frames was enough here; 300 is what the baselines use. Short runs (600 frames) are noisier.
* **Draw calls, triangles and memory are exact**: they do not vary at all.

### Two lessons about noise

* **Noise is not always the machine.** The first version of this table said that identical runs differed by 19% (short runs) and about 7% (long ones). That was the engine: the rigid-body world had two
  bugs that made a tumbling body forget its speed (see "Two bugs the stress scene found" in `docs/poc-decisions.md`), so every run did a different amount of physics work. Fixed, the same measurement
  varied by 2%. When a measurement is noisy, check that the thing measured is the same thing each time.
* **Nor is every difference the engine's.** The second version of the table, and the baselines made from it, were recorded in a slow state of the machine (see above); the same scene took a third less in a fast one.
  Both tables are right within their own session, which is the point: **the numbers in this table are the spread inside a session, not a promise about two sessions.**

### The spikes of the 1% low

Some frames take much longer than the rest: on battery about one in twenty took ten milliseconds more (a 1% low of 15 ms against a median of 3 ms); **plugged in, about one in a hundred does** (8 to 16 frames
in 1500, with a worst frame of 15 to 20 ms). The profiler shows where: in **"Acquire image" and "Present"**, the CPU waiting for the GPU or for the display, and not in any of the engine's own work. Some of
that is the composited window of macOS that the roadmap already notes (uneven frame times in a window, flat ones in native full screen). It means that for windowed runs on macOS the 1% low says more about the
display than about the engine, and the average, the median, the stages and the scopes are the numbers to trust.

## Where the engine allocates

A frame that allocates nothing is faster and does not hitch, so the profiler can count allocations: per frame (`stats().allocations`, the overlay's frame page, `allocations` in `frames.csv`
and `summary.json`) and **per scope** (`ProfileScopeRecord::allocations`, the scopes page, the summary's `allocationsPerFrame` for each scope, and the arguments of the events of the trace).

Counting is a build option, because it costs a little on every allocation: build with the **`profile` preset** (the release build, with link-time optimisation, and with the counter), and run the
programs from `build-profile/`. Do not time with it. Otherwise `stats().allocations.counted` is false and every number is 0.

```sh
cmake --workflow --preset profile
build-profile/lens_stress --cubes 1000 --bodies 300 --profile-out runs/allocs --profile-warmup 300 --profile-frames 600
build-profile/lens_profile_compare tools/baselines/phase15/stress-1k runs/allocs      # allocations.perFrame is a row when both runs counted them
```

What it counts: every call of `operator new` made by the engine's code (the library hides its symbols, so the program that uses Lens is not affected), and the physics library's allocator. **What it cannot see:**
memory that the graphics driver, the sound library and the operating system allocate, and plain `malloc`. It counts the calls and the bytes asked for, not what is still alive.

**What the engine allocated per frame in the stress scene** (the `profile` build, a window):

| | Step 16.1 (before any work) | After step 16.2 |
|---|---|---|
| Stress 1000 cubes, 300 bodies, overlay off | | **0.4**, all in "Physics step" |
| Stress 5000 cubes, 600 bodies, overlay off | | **0.76**, all in "Physics step" |
| Stress 1000 cubes, overlay on | 56 allocations, 143 KB | 35 allocations, 4.1 KB (the overlay's text) |
| Collector (a game with a HUD), overlay off | 17 | 9, all in the game's own `Update` and `Fixed update` |

Where it was, per frame, before step 16.2: the overlay's text 36, the physics events 10 to 11 (a list of every collider made again each frame, which is why the bytes grew with the bodies), the lights 5 to 6,
the GPU timings in "Acquire image" 4, the statistics' sort 1, the canvas text 7 and the see-through objects 1 (in a game). **What is left**: one allocation per physics step inside Jolt (the engine
cannot change it), the developer overlay's strings (a developer tool: 35 a frame while it is shown, nothing when it is off), and whatever the game itself allocates. The drawing of the scene, the entities,
the lights, the canvas and the statistics allocate nothing once their lists have grown.

## Culling

The renderer leaves out what the camera cannot see (`graphics.culling`, on by default): an object whose box is entirely outside the view is not given to the GPU, and a shadow caster whose shadow cannot fall on
anything in view is not drawn into the shadow map. The pass counters say how much: `stats().passes` has `entitiesSeen` and `entitiesDrawn` for each pass, and the overlay's GPU page shows "drawn of seen".

**What it gave** (alternating the build before it against the working tree, three runs each, release build, AC power):

| Scene | Scene draw calls | Record scene | Present | Frame |
|---|---|---|---|---|
| 100,000 cubes | 100,005 to 67,594 (-32%) | 7.76 to 6.50 ms (-16%) | 21.1 to 16.9 ms (-20%) | 52.9 to 45.3 ms (**-14%**) |
| 100,000 cubes, 4,000 bodies | 104,005 to 71,561 | 8.07 to 6.88 ms | 21.9 to 17.8 ms | 54.8 to 47.6 ms (-13%) |
| 5,000 cubes, 600 bodies | 5,605 to 4,109 | -10% | -17% | 6.1 to 5.7 ms (-7%) |
| 1,000 cubes, 300 bodies | 1,305 to 1,067 | -0% | -10% | 3.8 to 3.7 ms (-3%) |

**How much it culls depends on the scene, not on the engine.** The stress camera orbits *inside* the field of cubes with a view 1,000 metres deep, so it sees about half of everything; a scene where the camera
sees a small part of the world (a city, a level with rooms) culls far more. The shadow casters were hardly culled here for the same reason: with a view that deep, nearly every caster could shadow something in it.
The culling itself costs less than it saves: the CPU time to record the scene went *down*, because an object that is left out also skips its material lookup, its binding and its push constants.

**It must not change the picture, and that is tested at three levels:** a property test (3,000 random cameras and boxes: a box with a visible point is never culled), a property test of the shadow casters
(1,500 random suns, cameras and casters: a caster that is dropped is never hit by a ray from a point in the view towards the sun), and a render on a real GPU with culling on and off, which is
identical to the last pixel, shadows included. Both property tests and the GPU test were each shown to fail when the culling was deliberately broken.

## Instancing

Objects that share a mesh **and** a material are drawn in one call (`graphics.instancing`, on by default): the engine groups them, writes their model matrices into one vertex buffer (one per frame in flight,
growing by doubling), and the GPU reads a matrix per instance instead of the CPU sending one per draw. The shadow pass groups by mesh alone and writes, per instance, the sun's matrix times the model, computed on
the CPU so that the shadow depths are the same bits as before. Glass (blended) is not grouped: it is drawn one by one, farthest first, so that what is seen through it stays right. With the setting off every
object is an instance of its own (the same shader, one instance per draw), which is what the comparison tests use.

**What it gave** (alternating the build before it, `ddc0b11`, against the working tree, two runs each, release, 16 lights, same session; the GPU time is the control: same triangles, same machine state):

| Scene | Scene draw calls | Frame (average) | GPU |
|---|---|---|---|
| 100,000 cubes | 67,594 to 8 | 45.3 to 9.5 ms (**4.8x**) | 12.7 to 5.0 ms |
| 100,000 cubes, 4,000 bodies | 71,562 to 8 | 47.7 to 10.1 ms (**4.7x**) | 13.3 to 5.2 ms |
| 5,000 cubes, 300 bodies | 3,781 to 8 | 6.2 to 5.0 ms (-19%) | 3.7 to 3.9 ms |
| 1,000 cubes, 300 bodies | 1,013 to 8 | 5.0 to 5.0 ms (no change) | 3.7 to 3.8 ms |

The 8 calls are the few meshes and materials of the stress scene. **Small scenes gain nothing** (the 1,000-cube frame is dominated by the physics and the GPU here, and its median moves from run to run);
the gain is the per-draw cost of the driver, which is what the 100,000 cubes pay. The GPU also got faster at 100,000 cubes (fewer state changes, one draw for many). The machine was in its slower state for these
runs (GPU 3.7 ms for the 1,000-cube scene instead of 1.7), identically for both builds, which is why they are compared with each other and not with the stored baselines.

**It must not change the picture:** a render on a real GPU with instancing on and off, glass and shadows included, is identical to the last pixel. A steady frame allocates nothing (counted in the `profile`
build), and the buffers are made once (tests of the grouping, of the buffer growth and of the counts of draws and instances).

## Where the GPU time goes

The Chrome trace of a run has a GPU track with the time of each pass (`trace.json`, the thread named GPU). At 100,000 cubes the frame is **bound by the GPU**: 5.0 ms of GPU in a frame of 9.4 ms, with
the CPU waiting for it for 5.2 ms ("Acquire image"), and its own recording work (about 3.8 ms) hidden behind that. So making the CPU faster (parallel recording) would not have shortened the frame, and
the next gains were in the GPU. The pass times (100,000 cubes, 1280 by 720, 4x anti-aliasing, medium shadows, 16 lights, release, two runs alike):

| Pass | ms |
|---|---|
| Scene | 4.2 |
| Shadows | 0.7 |
| Tone mapping | 0.05 |

Changing one thing at a time (the Scene pass, in ms):

| | 16 lights | 1 light |
|---|---|---|
| 4x anti-aliasing | 4.3 | 1.6 |
| 2x | 3.8 | 1.6 |
| none | 3.2 | 1.4 |

**Most of the Scene pass was the lights** (2.7 of 4.3 ms), and the anti-aliasing is worth about 1 ms. The light loop went through every light for every pixel and did the whole of the lighting for lights
that were too far to reach it (the comment said they were skipped, and they were not). It now skips a light whose reach does not include the pixel, before doing anything else, and the fade is two
multiplications instead of a `pow`. **Scene 4.3 to 2.1 ms (-51%), the GPU frame 5.0 to 3.6 ms (-29%).** The picture is the same: a light is nothing beyond its radius (a test checks, on a GPU, that a
light that does not reach the floor leaves the picture identical to the last bit).

A small scene on this machine shows another thing: at 1,000 cubes the same Tone mapping pass (one triangle) took 2 ms in a run where the GPU was in its slow state and 0.05 ms in the fast one. A GPU
that has little to do is run at a low clock, and its passes take longer: this is the "machine state" that moves timings between sessions. It is the reason a benchmark must keep the GPU busy, and
why a small scene's GPU time is not its cost.

## Cascaded shadows

The sun's shadow map used to be fitted around *all the casters* of the scene: a city 400 metres across shared one map, and a pixel of it was 20 centimetres of ground wherever the camera was. It is now cut
by the camera: the view, from the near plane to `graphics.shadowDistance`, is cut into 3 slices by distance (`graphics.shadowCascades`; 1 to 4), and each slice has a part of the map, a quarter of it
when there are two or more. A slice's size is the sphere around it (which does not change when the camera turns, so the pixels do not crawl) and the sun's view is fitted to that, moved by whole
pixels. The first slice is small and has as many pixels as the last, which is big: **the near shadow is far sharper** (a pixel of the first cascade is about 2 centimetres of ground, and a single map over the same
range has 12; a test checks it is under a quarter). The shader picks the slice by the distance of the pixel from the camera, blends it into the next over the last tenth of its depth (the last into light, where the shadows
end), and never reads outside its own tile.

A caster is drawn into the cascades whose slice its shadow can fall on (the box of the caster, seen along the sun, against the slice's sphere, widened by what the filter can reach): the old culling, per
cascade. A property test (random suns, cameras and casters, rays from points of each slice towards the sun) checks that a caster that is left out never shadows its slice, and a GPU test that the picture is
identical with the culling off.

Cost (100,000 cubes, 1280 by 720, release, one run each, same session): the **GPU time of the Shadows pass is 0.15, 0.10 and 0.10 ms with 1, 3 and 4 cascades** (it was 0.67 ms for the whole-scene map
before: a camera that sees a part of the world draws only what can shadow that part). The CPU time to prepare the shadows goes from 1.5 to 1.8 and 2.0 ms (each cascade looks through the casters once). The map
does not grow: the same memory for any number of cascades.

## Spot lights

`SpotLight` is a point light with a cone: the entity's place, its forward direction (-z, as a camera looks), a reach, and an inner and an outer half angle in degrees (full light inside the inner, fading to nothing at
the outer, squared for a soft edge). Spot and point lights are **one list of at most 128** (the nearest to the camera), in the same uniform block and the same 16 by 9 tiles: a light is put in the tiles its sphere
of reach covers (the whole sphere, not the cone: more tiles than needed for a narrow spot, never fewer, which is the cheap and safe choice). A light is now 48 bytes (a third vec4 for the way it points and the
cosines of the two angles; a point light has -2 where the cone is) and the frame's uniforms are 11.6 KB, under the 16 KB every GPU allows. The shader's cost is a dot product and a clamp for a spot light, and a
test on the cone for a point one. **Cost** (release, 100,000 cubes, medium shadows, 4x anti-aliasing): the Scene pass was 1.7 to 1.9 ms with 16 and with 128 lights, against 1.5 ms when the tiles were measured;
soft shadows and cascades were added in between, so I cannot say how much, if any, of that is the bigger light. Tests: the collecting (place, reach, colour, direction, the cosines, angles that make no sense, the limit shared
by both kinds), the part and the scene file, and the pictures (a disc of light under a spot, widening with the cone, nothing when it points away, two lights add up, and the same picture with the tiles on and off; a frame
was looked at: two soft-edged discs, one white and one blue, adding where they overlap). **Not done:** shadows for spot lights (they are on the list for after the benchmark), a tighter bound of a cone for the tiles, and light
cookies (a picture projected by the light).

## Colour grading and vignette

`graphics.contrast`, `saturation`, `warmth`, `vignette` and `vignetteRadius` are applied in the tone mapping pass, after the curve (so they work on what a screen will show, from 0 to 1): warmth moves red up and blue
down (by a fifth at the extremes), saturation mixes with the luminance (Rec. 709), contrast turns around a middle grey of 0.18, and the vignette multiplies by 1 minus its strength times a smoothstep from the
radius to the corners. A neutral number (1, 1, 0, 0) is skipped in the shader, so the neutral picture is exactly the picture without them. The pass's push constants went from 16 to 48 bytes. **Cost: none
that can be measured** (a few multiplications for each pixel of a pass that reads three images already). The same functions are in C++ (`colorGrade`, `vignetteFactor`), tested with plain numbers, and a test draws
through the shader and compares with them at the middle and the corners. A picture was looked at: an orange wall, warmer and more vivid, darkening toward the corners in an oval (the vignette is of the picture, not a
circle). **Not done:** a lookup table (a "LUT") for a grade made in a painting program, per-channel curves, and shadows and highlights tinted apart.

## Fog

Fog is a part of the scene (`Scene::setFog`, scene file key `fog`), not a setting: it is content. The mesh shader mixes the fog's colour into every pixel it draws by the distance from the camera
(`exp(-(density * (distance - start))^2)` of the colour is kept; the height falloff thins the density at the middle of the way), and the particles fade into it. The cost is a distance, an exponential and a mix
for each pixel of the Scene pass, and **nothing measurable**: the Scene pass at 20,000 cubes was the same with and without fog in the noise of the runs (it is a few instructions, and the pass is limited by
the number of draws and the lights). The frame's uniforms grew by 32 bytes. Tests: the near cube is untouched and the far one turns toward the fog's colour (a frame was looked at: a grey cube, a slightly fogged
one, a blue one), no density or a start beyond everything gives the picture without it to the bit, more density is more fog, a falloff thins it, glass and particles are fogged too, and the scene file's
values are checked with messages that name the key.

## Depth of field

`graphics.dof` (off by default) blurs what is not at `dofFocusDistance`. It reads the scene image and the depth image (shared with the ambient occlusion and the reflections) and writes a blurred scene image of its own, which the tone
mapping reads instead of the sharp one; the glow and the reflections are added after, unblurred. For each pixel the blur is a radius in pixels: `strength * |d - focus| / d`, limited to `dofMaxBlur`, where `strength` is the
picture's height over twenty times the f-number (12.9 pixels at 720p and f/2.8) and `d` the pixel's distance in front of the camera (the sky counts as very far). The pixel is the average of 16 points on a disc of that radius,
turned differently in each pixel; a point nearer to the camera than the pixel counts only as much as it is itself blurred enough to reach this far, so a sharp thing in front does not smear into the blur behind it.
A pixel blurred by less than half a pixel is copied as it is.

**Cost** (1280 by 720, 4x anti-aliasing, release, two runs alternating at 20,000 cubes): the **Depth of field pass takes 1.0 to 1.1 ms of GPU**, plus 0.2 ms for the depth pass when nothing else needs it. Tests: with the focus on
the near cube it stays sharp and the far one is soft, and the other way round with the focus on the far one (the picture was looked at: a sharp cube beside a soft one); a wider opening and a higher limit blur more and the
limit is a limit; a narrow lens with a limit of one pixel is almost the picture without it; it works with 4x anti-aliasing. **Not done:** a blurred thing in front of a sharp one keeps a sharp outline (the blur only
spreads from the blurred pixel: the usual cost of a gather), no bokeh shapes or highlights, and glass and cut-outs are not in the depth.

## Reflections

`graphics.ssr` (off by default) lets a metal or a smooth surface show what the picture has in the direction of the mirror. It shares the depth image of the ambient occlusion (the pass that draws the opaque things
again), which now holds, for each pixel, the normal in two numbers (octahedral), how much the surface reflects, and the distance: the reflectivity is `(0.04 + 0.96 * metallic) * (1 - roughness)^2` of the material
(a number for the whole material, pushed with each draw; textures of roughness and metal are not read), so a plain rough thing reflects nothing and costs nothing in the next pass. Then one full-screen pass
marches a ray for each pixel that reflects: 48 steps through the view along the mirror direction, a different start in each pixel of a 4 by 4 block, a hit where the ray goes behind what the depth image
shows by less than about two steps, refined by halving the last step five times; the colour is read from the scene image and weighted by the reflectivity (more at a slant, Schlick's), fading toward the
edge of the picture, with the distance travelled, and when the ray comes back toward the camera. The tone mapping adds the result to the scene (a third image it can read).

**Cost** (1280 by 720, 4x anti-aliasing, release, two runs alternating at 20,000 cubes): the **Reflections pass takes 1.3 to 1.4 ms of GPU**, plus 0.2 ms for the depth pass (not needed again if the ambient occlusion
is on). Tests: a polished floor shows the red cube under it (the picture was looked at: a mirrored block under the cube, a little dimmer), a rough plain floor is the same picture with the setting on, more intensity gives
more, an intensity of 0 is no reflection to the bit, it works with 4x anti-aliasing; the passes are counted on the null backend and the interfaces of the shaders checked. **Not done:** no blur by roughness
(every reflection is a mirror's), no reflection of what is not on the screen (the environment is lit in already; a probe would be another step), glass and cut-outs are not in the depth, and the hit can miss a
thin thing at a long distance (the steps are coarse: 0.4 m at 20 m).

## Ambient occlusion

`graphics.ssao` (off by default) dims the ambient light where less sky can reach: creases, corners, under things. The scene's own depth is anti-aliased, which no shader of the engine can read (no multisampled
textures in the rendering interface), so the pass draws the opaque things **again** into a one-sample image of its own (the normal in camera space and the distance from the camera, 12 bytes a pixel with its depth
buffer), reusing the grouped instance data of the scene pass (`ScenePass::prepare` is the first half of `record`, so nothing is collected twice). Then sixteen points in a half sphere above each pixel are looked
up in that depth (turned a different way in each pixel of a 4 by 4 block), and a 4 by 4 blur that does not cross the edge of a surface takes the pattern out. The scene's shader multiplies the **ambient** light
by the result: the sun's and the lamps' light are not dimmed (an occlusion applied to the whole picture, which is cheaper, darkens lit surfaces, and is what ambient occlusion is most often blamed for).

**Cost** (1280 by 720, 4x anti-aliasing, release, two runs alternating at 20,000 cubes): the **Ambient occlusion passes take 1.2 to 1.4 ms of GPU** (measured on its own with reflections, the depth pass is 0.2 ms at 20,000 cubes and the two full-screen passes are the rest; at 100,000 cubes the whole is 1.7 ms, the depth pass growing with the number of draws), the
Scene pass is not slower, and the CPU spends 0.4 ms recording it at 20,000 cubes (1.7 at 100,000, which includes the collecting that the scene pass then no longer does). Memory: 20 bytes a pixel, 18 MB at
1920 by 1080, made when it is first on.

Tests: a cube on a floor under ambient light only shows a crease at its foot (darker by more than 25 of 255) while the far floor is within 1 level, a floor with nothing on it is not darkened, more radius and more
intensity darken more, an intensity of 0 is no occlusion to the bit, and it works with 4x anti-aliasing; the passes and the images are counted on the null backend; the three shaders' interfaces are checked against
the C++ side. **Not done:** glass and cut-outs are not in the depth (a cut-out receives the occlusion of what is behind it), no horizon-based or temporal version, and the radius is in metres at any distance (a
far crease is a few pixels).

## Particles

`ParticleEmitter` entities make particles on the CPU (`ParticleSystem`: a place, a velocity and an age each, a generator seeded by the emitter, one update a frame, nothing allocated in a steady frame, counted
in the `profile` build) and the renderer draws them in the Scene pass after the glass: one instanced draw for each emitter, six vertices a particle made by the vertex shader, no vertex buffer, 32 bytes of
instance data. Additive emitters need no sorting; alpha emitters are sorted far to near on the CPU.

**Cost** (`lens_stress --particles N`, 1,000 cubes, 1280 by 720, release, in a steady state after 1,200 frames of warm-up, so all N are alive): 100,000 particles: Scene GPU about the same as none (2.5 against
2.9 ms: the machine state moves more than that), CPU 0.13 ms to update and 0.17 ms to collect; **500,000 particles: Scene GPU 5.7 ms against 2.9 (about 2.8 ms for 500,000 overlapping blended dots, which is
fill rate), CPU 0.6 ms to update and 0.85 ms to collect**. A million is allowed by the program (ten emitters) and is the benchmark's fill-rate test. Not done: simulation on the GPU, and particles that
are lit, cast shadows or collide (all would be separate steps).

## Bloom

Light brighter than white glows (`graphics.bloom`, off by default; `graphics.bloomIntensity`, 0.2). The scene's HDR image is cut to what is brighter than 1 (over a soft edge of half a unit), made smaller step by step,
each half the size of the one before with a 13-point filter, and made bigger again, adding at every step the image of that size from the way down (a 3 by 3 tent): a bright core and a wide soft halo.
The tone mapping adds it to the scene before the exposure and the curve. The chain has 6 levels at 720p (2 passes for each but one: 11) of 16-bit images at half the size or less (about 3 MB at 720p in all),
and is made the first time bloom is on, so a game that does not use it pays nothing, not even the memory or the pipelines.

**Cost** (20,000 cubes, 1280 by 720, release, three runs alternating on and off): the **Bloom pass takes 0.22 to 0.25 ms of GPU** and 0.003 ms of CPU to record; the frame is within the noise of the run
without it. Tests: the chain and its passes counted on the null backend; on a GPU a uniform image shows the threshold (nothing glows below it, more with more intensity) and a lamp shows a halo around it with
the far corners still dark. Not done: the glow of a very small bright point is a fixed filter (fireflies from a single very bright pixel are spread, not removed: the usual cure, an average weighted against
brightness on the first step, is the next step if it shows), and the threshold and the knee are not settings.

## Soft shadows

The shader's filter was 3 by 3 pixels of the shadow map: every edge was the same, hard width. The sun is not a point, and a real shadow is sharp where the thing touches the ground and blurred where it is high
above it. It is now percentage-closer soft shadows: for a pixel, look around it at 16 points of a disc for what is between it and the sun (the blockers), take their mean distance above the pixel, and
blur by that distance times the size of the sun in the sky (`graphics.shadowSoftness`, in degrees, 1 by default), over 16 more points. The disc is turned a little differently at each pixel (a noise of
the pixel's place), so the points show as fine grain and not as bands; the blur is between one pixel and 12 pixels of the map. A wide blur reads the map far from the point, where a tilted
surface is deeper or shallower, so the bias grows with the blur.

Tests, on a GPU: the edge of a shadow takes more pixels of the picture the softer the sun is (147, 196 and 694 pixels for 0, 1 and 4 degrees); a shadow of a cube touching the floor has a sharp edge
and that of a cube 6 metres above it a soft one (120 against 472 pixels); and a lit face of a cube and the floor stay flat to within 3 of 255 for any softness and 1 or 3 cascades (that test fails with the
bias taken out, which is what it is for).

**Cost: none that could be measured.** The Scene pass at 100,000 cubes took 2.3 to 2.6 ms with softness 0, 1 or 4 (three runs each, alternating): the number of lookups is the same whatever the blur.
Compared with shadows off, the numbers are not a measure of the cost: the same scene without shadows took 2.9 to 3.8 ms, *longer*, because the GPU runs at a lower clock when a frame gives it
less to do (the machine state of the Instancing section). The shadows are in the frame time of any scene that has them, and this one has them in 0.15 ms of the Shadows pass and a lookup in the Scene pass that
the clock hides.

## Many lights

The picture is cut into 16 by 9 tiles, and for each tile the renderer lists the point lights that can reach it (their reach, a sphere, seen from the camera; at most 32 a tile, the nearest to the camera first). A pixel
looks up its tile and goes through that list, not through every light. The engine holds up to **128** lights (the nearest to the camera) where it held 16. The lists are made on the CPU (a few microseconds) and
sent with the frame's other data (9 KB, under the 16 KB that any GPU allows a uniform block).

GPU time of the Scene pass at 100,000 cubes, 1280 by 720, 4x anti-aliasing, medium shadows, release (`graphics.lightCulling` on and off):

| Lights | Tiles (on) | Every pixel checks every light (off) |
|---|---|---|
| 16 | 1.5 ms | 2.7 ms |
| 64 | 1.5 ms | 3.9 ms |
| 128 | 1.6 ms | 3.8 ms (the 32 nearest only) |

**128 lights cost what 16 did**, and the 16 are cheaper than before (2.1 ms with the check of reach alone). The picture is the same as with every pixel checking every light, to the last bit, for scenes where
no tile has more than 32 lights (a GPU test with 12 lights in a grid and 28 scattered ones, which also fails when the rectangle of a light is deliberately made too small). That limit is gone (the lights popping, #16 (lights that appear and disappear): the tiles have masks of 128 bits now, and the picture is the same for any scene). A property test checks, for random
cameras and lights, that every point inside a light's reach has the light in its tile's list.

## Motion blur

`graphics.motionBlur` (off by default) averages the picture along the way each pixel moved since the last frame: twelve taps on the line from where the pixel is to where it was (worked out like the temporal
anti-aliasing does: from the velocity image, or for the sky from the camera's two matrices), centred on the pixel and started a different share of a step in for each pixel so the grain is fine. `motionBlurStrength` is how much
of the frame's movement is in the line (0.5: a shutter open half the frame); the line is cut to 24 pixels so a jump of the camera does not wipe the picture out, and a pixel that moved less than half a
pixel is copied as it is. It reads the depth of field's image when that is on, and the tone mapping reads its result. Things that move by themselves blur too (see "Velocity" below).

**Cost:** one full-screen pass, 1280 by 720. In the stress scene, whose camera hardly moves, it takes 0.012 ms because nearly every pixel takes the early exit; **the cost with a moving camera was not measured**
(twelve taps a pixel, in the range of the depth of field's sixteen, 1.0 to 1.1 ms). Memory: 8 bytes a pixel (7.4 MB at 1280 by 720), made when it is first on.

Tests: the pass and its image are counted on the null backend, also together with depth of field and temporal anti-aliasing and when turned off; on a GPU a camera that moves 0.3 m a frame gives edges 200 soft pixels
against 0, a cube that moves by itself with the camera standing still gives 300 against 0 (it was 0 when only the camera was followed), and a camera that stands still gives the same picture to the bit with and
without the setting. **Not done:** blur of glass and particles (not in the velocity image: they take what is behind them), and a cut of the line at the edge of a sharp object in front.

## Temporal anti-aliasing

`graphics.taa` (off by default) draws every frame shifted by a fraction of a pixel (a Halton sequence of 8 shifts, put in the projection matrix, so every shader, the depth pass and the particles are shifted
the same) and blends it with the frames before. Where a pixel was in the last frame is in the velocity image (see "Velocity" below) for what was drawn, and follows from how the camera moved for the sky; the
history is read with a cubic filter (Catmull-Rom: a linear read, every frame, would blur it more each time) and brought inside the range of colours around the pixel in this frame (3 by 3) so what changed is not trusted, and the blend is made on colours squeezed by their brightest channel so one very
bright pixel does not glitter. Two passes: the blend and a copy of its result to the history; everything after (depth of field, reflections, glow, tone mapping) reads the result.

**Cost** (1280 by 720, release, 5,000 cubes, 32 lights, 4x anti-aliasing): the first version, which followed only the camera, took **0.18 ms** for its region and made the frame 0.3 ms longer (2.09 to 2.38 ms,
in a fast machine state). With the velocity image, the cubic history read and the nearest-depth velocity, three runs alternating with the setting off in one session (a slower machine state: everything is about
1.4 times that, the off runs are 3.4 to 3.95 ms): the **region takes 0.41 to 0.6 ms**, the **depth pass 0.25 to 0.32 ms** (0.16 for the plain one, which is what ambient occlusion, reflections and depth of field still
use) and the frame **1.2 to 1.3 ms longer**. That is what a velocity for each object costs, and it is paid only with `taa` or `motionBlur` on. Memory: 16 bytes a pixel for the result and the history (14.7 MB at
1280 by 720), and 4 more for the velocity, made when it is first on.

Tests: the shifts stay inside a pixel, are all different and average to the middle; a point straight ahead lands the shift from the middle at any distance; the reprojection of an unmoved camera is the identity
(checked on a GPU as well: a shader that shows the offset gives exactly 0 for a still camera and grows with the camera's step); slanted edges get in-between steps over frames (189 soft pixels against 0) and the bright area
stays the same, also with a camera that moves; the passes and images are counted on the null backend. A cube that moves 0.05 m a frame blends to the picture of a cube that stands where it ended (53 pixels differ
by more than 40 of 255, out of 2466 that are lit, the edges still settling), where following only the camera gave 344: the trail. **Not done:** sharpening, and a jitter that is turned off while the camera cuts to
another place.

## Velocity

The depth pass (`DepthPass`, which `AoPass` reads) writes two images in one go when `taa` or `motionBlur` is on: the normals and distance as before, and for every pixel **where its point was in the last frame**, as a
step from where it is now, in picture units (two 16-bit numbers). It comes from the matrix each thing had the last time it was drawn (`ScenePass` keeps one for each entity, with the number of the frame, so a thing
that was not drawn in the frame before, a new one or one that was out of view, has no velocity) and from last frame's camera, and the shift of the temporal anti-aliasing is taken out of it. The instance data of the pass
is the matrix and the old one (128 bytes a thing instead of 64), made only for this pass. What was not drawn (the sky) has none, and moves as the camera does. At an edge the velocity is taken from the pixel nearest
to the camera in the 3 by 3 around, so a moving thing keeps its own at its border. The glass and the particles are not in the pass: they take what is behind them.

Tests: a cube that moved 0.6 m has the velocity that its front's two places in the matrices give (on a GPU, read back with `Device::readRenderTexture`), a cube and a camera that stand still have none, a camera that
moved gives what its two matrices give, and the shift of the temporal anti-aliasing is not in it (a shader that does not take it out fails the test); the null backend checks the attachments, the formats of the pipeline
against the image's and the reads before drawing.

## Particles with temporal anti-aliasing

With `taa` on the particles are not drawn in the scene pass but **over the result of the blend**, after the history has been kept: they have no velocity, so the blend would smear them, and it cannot tell them from what
is behind them. The pass keeps what is in the image (`RenderingDesc::keepColor`) and tests each particle against the depth image in the shader (the image has no depth buffer), with the shift of the projection taken
out so the edges of the particles do not shimmer. Without `taa` they are drawn in the scene pass as before. Tests: with a wall in front of the emitter they add nothing (a shader without the depth test fails with 51120
against 3247), with none they are as bright as without `taa`; the pass and its draws are counted on the null backend and the pass is in the statistics once either way.

## Global illumination

`graphics.ssgi` (off by default) adds one bounce of light between things on the screen: a red wall tints the floor next to it, a lamp lights the corner behind it. Each pixel of an image half the size of the
picture sends **four rays** over the half sphere above its surface, spread by the cosine (the way diffuse light arrives) and turned differently in each pixel and each frame; each ray is marched through the depth
image in eight steps that grow, up to `ssgiRadius` metres. Where a ray passes behind a surface that faces it, it reads that surface's light from **the picture of the last frame**, at the place the point was then
(its velocity): the scene of this frame is not drawn yet, because the scene's shader is what uses the result. A pass blends the result with the earlier frames along the velocity (nine tenths stay, the history
brought inside the range of the neighbours), and a 5 by 5 blur that does not cross a surface's edge smooths it. `mesh.frag` adds it, times the surface's colour, to the diffuse light (shiny metals have no diffuse
colour, so they take none). It needs the depth pass with the velocity, which it turns on, and a frame before it has anything to read: the first frame, and the one after the images it reads are made again, are black.

**With light probes.** The alpha of the result is the share of the four rays that met a surface (blended over frames and blurred like the light). Where it is high, the scene's shader scales the light of the probes
by one minus it: the picture knows what is near there, and the probes (baked with that wall in them) would count it a second time. Rays that meet nothing leave the probes' light as it was. On a white floor
next to a dim red lamp wall (a metre or less from it), the red gain is 35.3 with the probes alone, 11.9 with the rays alone, and **34.2 with both**; added without the rule it is 45.2 (the two added, 47.1). The rays
only reach 2 metres, so further from the wall they leave the probes nearly all of it (over 0.6 to 2 metres the gains are 31.4, 5.3 and 29.4). With no global illumination, and before the first frame it can read, the result
is clear in the alpha too, so the probes keep all their light.

**Cost** (1280 by 720, release, 5,000 cubes, 32 lights, 4x anti-aliasing, with temporal anti-aliasing, motion blur and reflections on, three runs each alternating, a steady machine state): the first version, with
eight rays of ten steps, took **2.1 ms** for its region and made the frame 2.3 ms longer (3.4 to 5.7 ms). With **four rays of eight steps** it takes **1.3 ms** and the frame is **1.45 ms longer** (3.37 to 4.81 ms),
and the picture does not change in the test scene (the red gain at the floor next to the wall is 32.9 and 32.3 of 255). The trace is most of it; the blend and the blur are the rest. Memory: three images of half the
size, 8 bytes a pixel (2.8 MB at 1280 by 720), made when it is first on.

Tests: a red glowing wall gives the white floor next to it a red gain of more than 8 (about 32 of 255) and the floor far from it none, green and blue gain much less than red, an intensity of 0 is the picture
without the setting to the bit, twice the intensity gives more, a ray of half a metre finds nothing 1.2 metres from the wall and one of three does, it works with temporal anti-aliasing, with probes the wall is counted once (a shader that does not scale the probes' light fails with 45.2 against a limit of 44.2), and the result, its alpha too,
is zero to the last bit with no picture to read and over nothing but sky (on a GPU, read back); the passes, the images and the black first frame are counted on the null backend and the three shaders' interfaces are checked. **Not done / known:** it only knows what is on the screen (what is out of view or behind a thing bounces
nothing), the light of glass and particles is in the picture it reads but they themselves take none, the light that it adds is in the picture of the next frame (so the bounce feeds itself: with a surface that
keeps most of the light, a close wall and a long radius it brightens over a few frames before it settles), and faint vertical bands show in the far part of a long smooth gradient.

## Light probes

Baked on the CPU, at the request of the game (`Engine::bakeLightProbes`): each probe is six renders of 64 by 64 pixels by a second renderer, read back and reduced to six colours. Release build, Apple M4 Pro,
a 7 by 3 by 7 volume (147 probes) in a small scene: **0.7 s for one bounce, 1.2 s for two** (each extra bounce renders everything again, seeing the previous probes), about 4.6 ms a probe. Nothing is paid
per frame except one texture read of eight probes (six texels each) per lit pixel while the camera is inside a baked box; the shader cost was not measured separately.

## Threads

The physics simulation runs on worker threads (`settings().performance.threads`, see [docs/threading.md](threading.md)). **Time a step, not a frame:** the simulation runs in real time, so a faster frame owes
fewer steps, and "the physics took less time per frame" can be nothing but that. The cost of one step is the total `physicsStepMs` over the total `physicsSteps` of `frames.csv`.

**How it scales** (Apple M4 Pro, 10 fast + 4 slow cores, 3,500 bodies in an arena, 200 cubes, one run for each count, so about, not exact; the step with one thread is 9.8 ms):

| Threads | 1 | 2 | 3 | 4 | 6 | 8 | 10 | 12 | 14 |
|---|---|---|---|---|---|---|---|---|---|
| Step (ms) | 9.77 | 5.50 | 3.85 | 3.07 | 3.50 | 2.48 | **2.43** | 3.06 | 2.93 |
| Faster by | 1.0x | 1.8x | 2.5x | 3.2x | 2.8x | 3.9x | **4.0x** | 3.2x | 3.3x |

It goes up to about 4 times and flattens, and it **gets worse when the slow cores join** (12 and 14 threads): the fast ones wait for them at the end of every step. That is why `threads = 0` is the number of
fast cores on a machine that says it has two kinds (10 here), and all the hardware threads elsewhere. On the machine's own default:

| Scene | 1 thread | 4 threads |
|---|---|---|
| 3,000 bodies, 1,000 cubes: step | 9.13 ms | 2.74 ms (3.3x) |
| 3,000 bodies: frame | 10.2 ms | 6.2 ms (-39%) |
| 100,000 cubes, 4,000 bodies (the "max" scene): step | 9.85 ms | 2.88 ms (3.4x) |
| 100,000 cubes, 4,000 bodies: frame | 97.8 ms | 55.0 ms (-44%) |

(The GPU time, the control of these comparisons, moved by up to 20% between the settings of the max scene: a GPU that is idle for longer in a slower frame may run at a lower clock, so for a comparison
between frame times of very different lengths, trust the step times, which are the engine's own.)

## Baselines

`tools/baselines/phase15/` holds the numbers of the engine before the work on speed (phases 16 to 18 of the roadmap): the `summary.json` of `lens_stress` in two sizes, each **the middle of three
runs** (by average frame time), recorded on the release build:

```sh
build-release/lens_stress --cubes 1000 --lights 16 --bodies 300 --profile-out runs/stress-1k --profile-warmup 300 --profile-frames 1500
build-release/lens_stress --cubes 5000 --lights 32 --bodies 600 --profile-out runs/stress-5k --profile-warmup 300 --profile-frames 1500
```

What they show about the engine today (1000 cubes): a frame takes about 2.6 ms on average and 2.4 ms in the middle (382 frames a second); a **draw call for every entity** (1305 draws for 1305 entities, 5605 for 5000 cubes), no culling,
no instancing (these baselines were recorded before phases 17.1 and 17.2: a new run draws far fewer); and the "Scene" pass is what costs most, which is what phase 16 changes. Compare a new run with them with the command above: the **draw calls, triangles and memory are exact**
(they do not vary), so a change in them is real; the times vary by about 2% from run to run, as the table says.

### How far the scene goes today

`--cubes` has no limit of its own (it is the number of entities: 500,000 take 0.06 s and 74 MB to make without a window). What limits it is the frame time, and it grows in a straight line, because every
cube is a draw call and nothing is culled. One short run each (30 frames of warm-up, 90 recorded, 16 lights, no bodies, the same machine, plugged in, and settings as the baselines), so these are about, not exact:

| Cubes | Frame | | Draw calls | Triangles | CPU recording | GPU | Process memory |
|---|---|---|---|---|---|---|---|
| 1,000 (the baseline, with 300 bodies) | 2.6 ms | 382 fps | 1,305 | 15,660 | 0.3 ms | 1.7 ms | 115 MB |
| 20,000 | 13.7 ms | 73 fps | 20,005 | 240,060 | 3.8 ms | 4.6 ms | 196 MB |
| 50,000 | 30.3 ms | 33 fps | 50,005 | 600,060 | 9.5 ms | 8.4 ms | 264 MB |
| 100,000 | 57.4 ms | 17 fps | 100,005 | 1,200,060 | 19.1 ms | 14.6 ms | 405 MB |

About half a millisecond per thousand cubes once there are many (the small scene is cheaper per cube). The same numbers were measured on battery and plugged in: they do not depend on it for scenes this heavy. The other limits: **`--bodies` at most 20000** (the physics holds `physics.maxBodies` bodies, 4096 by default; the program raises it for what it makes). **Use the release build for many bodies**: a debug build runs Jolt's own checks and profiler, and the build optimises Jolt (`-O2`, which made 2,000 bodies 16 times faster: 148 ms a step without it, 8.9 ms with it) but the step is still about 20 to 100 times slower than release, and it grows faster than the number of bodies once they pile up (8,000 bodies: 225 ms a step in debug, 2 to 6 ms in release). A step that costs more than its 16.7 ms makes every frame run the most steps allowed (8), under 1 frame a second. The bodies start in layers over the whole arena, so they fall together, land and pile: in release, 8,000 bodies, 600 frames from the start, the step went from 1.9 ms (falling) to 2.9 (landing) to 5.8 ms (the pile), and the frame averaged 8.7 ms with a worst of 78 ms. Record from frame 0 with a long profile (`--profile-warmup 0 --profile-frames 600`) to see all three, and **lights beyond 128 are made but not drawn** (the engine draws the 128 nearest the camera).
These are the numbers phase 17 moved: see "Culling" and "Instancing" above for what they are now (the 100,000 cubes of this table draw in 8 calls).

A baseline is only good for the machine it was made on, in the state it was made in (the tool says so when the GPU differs, and when the GPU's time moved for the same drawing). When you work on another machine, record your own first, on the commit before the change.

## Overhead: what a piece of the engine costs

A wall-clock difference of a few microseconds is mostly noise, so overhead is not measured as one subtraction (decision #162, ticket #167 (overhead method)). `lens_overhead` (`tools/overhead/`) does this:

1. **Rounds, interleaved.** The baseline and the variant take turns in each round, and which goes first alternates, so a slow drift of the machine moves both.
2. **Paired differences with an interval.** The overhead is the mean of `variant - baseline` over the rounds, with a 95% interval (resampling with a fixed seed: the same numbers give the same interval).
3. **An A/A run measures the noise.** The same workload against itself, in the same session. Its interval's reach from zero is the **noise floor**. An overhead is *measurable* only when its interval leaves zero **and** its mean is larger than the noise floor; otherwise the answer is "not measurable above the noise".
4. **Scaling is the gate** (`fitScaling`, `scalingMatches`): overhead against the size of the scene, fitted by least squares with an interval on the slope. Armed and Watch must be **flat** (the slope's interval reaches zero); a cost that grows with the scene fails even when every value looks small. Deep may be linear.
5. **The history.** Each run adds its results (scenario, mode, mean, interval, noise floor, date, machine) to `tools/baselines/overhead/results.json`, and the gate compares with the latest earlier result of the same scenario and mode: it fails on a rise beyond the larger noise floor, and never on less than 1 microsecond a frame. Compare in one machine state (see above), and read the machine on each result.

```sh
cmake --workflow --preset release          # builds build-release/lens_overhead
build-release/lens_overhead                # the scenario telemetry-off; exit 1 when the gate fails; --no-save to only look
```

Each scenario is a file of its own in `tools/overhead/` (`Scenario.hpp` says what it is; adding one is adding a file, a line in `Scenarios.cpp`; the harness is `main.cpp`). Scenarios today: `telemetry-off` (100 topics that are Off against no topics, and topics that were on and are Off again against ones that never were), `stats-frame` (what recording the statistics costs a frame) and `lights-record` (what telling the choice of lights costs in Watch, at 200, 1000, 5000 and 20000 lights: the gate also fits the overhead against the size of the scene and fails when it grows; use `--rounds 60 --frames 100`, a bigger scene is slow). `thumbnail` (the frame thumbnail of Watch against none, in a renderer on the null device with 400 things: the engine thread's work to record the small pass and the copy and to read and keep the frame that came back; the GPU's own time is not in it, see below). `inspect-modes` (needs a build with the inspection server: `build-profile/lens_overhead`): a running headless engine with no server (Off) against one with the server and a tool that has said hello and does nothing (Armed), and one with Watch chosen; the cost of a connected tool, in time. **The work is counted too**: `trace.topics` says for each topic the signals it has written and their bytes, the topics `telemetry.signals`, `telemetry.bytes` and `telemetry.ringUsed` say what each frame wrote and how full the ring is, and the inspector's own cost is in the profile as the scopes `Inspect: pump` (running the requests and pushing the events) and `Inspect: trace` (the trace subscriptions): the time the engine is held waiting for the tool is not in them. **The thumbnail (#168)** costs the engine's thread about 2 microseconds a frame (`lens_overhead --scenario thumbnail`, profile preset: 2.09 µs, interval 2.02 to 2.16, against a noise floor of 0.35 µs on a busy machine) and the GPU about 0.17 ms in the region `Thumbnail` (Collector in a window, 4 by 4 samples a cell; with 8 by 8 it was 0.49 ms, which is why it is 4 by 4), a thirtieth of a 6 ms frame. It is off in Armed. The results of the first sessions are in `tools/baselines/overhead/results.json` and in the ticket of the method (#167).
