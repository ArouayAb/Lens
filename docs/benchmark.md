# The benchmark (Phase 20)

`games/bench` (`lens_bench`) is a game built on the public API, like Collector. It runs a demo, in the manner of 3DMark, that uses every feature of the engine, measures it, and scores it. This page is the plan, how
to run it, and **the findings**: what the benchmark showed about the engine. **The engine is not changed during Phase 20**: a bottleneck, a missing feature or a bug found while building the benchmark is written
down here (and worked around inside the benchmark if it can be), and fixed after the benchmark is done.

## Rules of the benchmark (decided 2026-11-28)

* **A GPU test must not be done by the CPU.** If the benchmark would have to do on the CPU what the engine should do on the GPU (displace a road from a height map, animate the vertices of the water, blend materials), it does
  not: the missing feature goes into the findings below, the scene is built without it, and the engine gets it after the benchmark. The one exception made so far is the water (finding 10), whose waves are made once
  at load time and only switched between during the run; it stays marked as a workaround.
* **If memory blocks, the engine work comes first.** Texture compression and texture streaming are the two things that stand between the benchmark and the look it is meant to have. When the world no longer fits,
  they are done before more content is added (see "The engine track" below).
* **Photorealism is the long-term aim of the engine.** The benchmark shows what the engine cannot do yet, as findings; it does not hide it.

## What was decided (2026-11-28)

* Push the engine and the machine to the limit: the physics scene uses everything that loads the CPU (as many bodies as the engine holds, every thread, characters, queries, events, sounds, particles, entities), the
  graphics scenes use every graphics feature at its best, and the visuals are as good as they can be made.
* **Real assets**, not generated ones: models, materials, skies and sounds downloaded from free CC0 sources (below).
* A **coherent demo**, not unrelated tests: one world told in scenes.
* **Resolution** `720p`, `1080p`, `1440p` or `4k` and **window mode** `windowed`, `borderless` or `fullscreen` are chosen on the command line, and every result says what it was run at.
* **Calibration:** the reference is **this machine** (Apple M4 Pro) at the `ultra` preset and 1080p, with the best-looking and smoothest physics it can run. That run scores **10,000** in every scene and overall.
  A faster machine scores more, a slower one less. Scores only compare between runs of the same preset and resolution.
* Downloads are allowed; how the assets reach the repository is decided later (they are git-ignored now).

## The world: the Drowned Docks

An abandoned industrial waterfront at night, in fog (decided 2026-11-28, replacing the first idea, a smugglers' cove: the free libraries have almost no realistic houses, and the realistic buildings they do have
are ruins and warehouses). Concrete aprons and cracked yards, a photoscanned ruin and brick warehouses, factory fronts, harbour cranes with searchlights, stacks of shipping containers, abandoned cars and a bus,
street lamps along a wet road, fires in barrels, the wrecks of old ships in dark moving water, a rotten jetty, rain and mist. The scenes are acts of one demo (the camera follows authored paths, with cuts):

| Scene | What it is | What it loads | Score from |
|---|---|---|---|
| **Avalanche** | the container stacks on the quay give way and spill across the apron, into the road and the water | tens of thousands of rigid bodies, every thread, collision events driving sounds and sparks, characters, raycasts, entities | physics step time |
| **Docks** | a flight along the waterfront, the yard and the ruin | hundreds of lamps and spot lights, cascaded shadows, light probes, fog, million-triangle scans, instanced everything | GPU frame time |
| **Patrol** | guards and drones on routes through the yard | thousands of raycasts and sweeps a frame, many moving characters, many scripted entities | frame time (CPU) |
| **Storm** | the docks in a storm: rain, mist, glass, fire | particles by the 100,000, glass and blended things, big textures, the whole post chain | GPU frame time |
| **Finale** | everything above at once | all of it | frame time |

The scene `docks` (the whole world filmed once) is what the scenes are made from; it is also the first measurement.

## How to run

```sh
python3 tools/fetch_bench_assets.py && python3 tools/fetch_bench_audio.py      # once: ~1.3 GB into games/bench/assets (git-ignored)
build-release/games/bench/lens_bench                                           # 1080p, windowed, ultra, every scene
build-release/games/bench/lens_bench --resolution 4k --window borderless --results run.json
build-release/games/bench/lens_bench --scene cove --quick                      # a few seconds, to try things: no score
```

Options: `--resolution 720p|1080p|1440p|4k`, `--window windowed|borderless|fullscreen`, `--preset low|medium|high|ultra`, `--scene a,b|all`, `--seconds N`, `--quick`, `--load X`, `--stress`, `--check-camera`, `--check-world`, `--results FILE`,
`--profile-dir DIR`, `--seed N`, `--assets DIR`, and the options of every Lens program (`--help`). Measure with a **release build**, on AC power, with nothing else running: the machine's state moves timings.

**The scenes** (`--scene`): `docks` (the street and the waterfront, scored by the frame), `avalanche` (6,000 crates collapse, scored by the cost of a physics step), `patrol` (guards and drones moved and
questioned every frame, scored by the frame), `storm` (the docks with 200,000 particles of rain, mist and lightning), `finale` (everything at once, counts double). **The score** of a scene is its reference
divided by what it measured, times 10,000; the overall score is the weighted geometric mean. The references are the medians of three full runs on the reference machine (`python3 tools/calibrate_bench.py`
writes `games/bench/logic/References.inc`; the run-to-run spread was under 5%). **`--stress`** runs the scenes that can take more load (`avalanche`, `patrol`, `storm`) again and again at 0.5, 1, 1.5, 2, 3, 4, 6 and 8 times
the load (`--load X` sets one), until each measures twice its reference, and says how far it held and whether the CPU or the GPU limited it (docks, 2026-11-28, ultra: avalanche 2.0x, patrol 1.0x, storm 4.0x, each by the CPU).
Only a run at load 1 has a score. **`--check-world`** builds every scene and checks that every model placed on the ground rests within 5 cm of it (the lowest point of its meshes against the ground it was placed on: all 2,082 props of the docks do); **`--check-camera`** builds every scene and walks its camera path (every 0.1 s) through the boxes of everything that has a mesh, saying where the camera is inside or within 0.6 m of a solid, or looks at one closer than 2.5 m; its exit code is 0 when every path is clear. Run it after changing a scene or a path (cranes and container stacks have big boxes, so the paths run high over the street or beside them). The baseline run is in `tools/baselines/phase20`.

A window is needed (the renderer exists only with one). On a Retina screen the window is made in screen units, so the benchmark asks for the size that gives the pixels that were chosen; where the screen is not big
enough it says what size the picture really was, and writes it in the results.

## The assets

| What | Source | Licence | Fetched by |
|---|---|---|---|
| 80 models (ships, jetty, street lamps, barriers, fences, fire escapes, factory and apartment fronts, tyres, hydrants, barrels, props) at 1k or 2k textures | Poly Haven | CC0 | `tools/fetch_bench_assets.py` |
| 12 night and twilight skies (4k HDR) | Poly Haven | CC0 | the same |
| 38 PBR materials (concrete, asphalt, brick, rust, planks; colour, normal, roughness-metal-occlusion; 2k) | Poly Haven | CC0 | the same |
| 23 realistic models: a photoscanned ruin, brick warehouses and factories, cranes, containers, abandoned cars and a bus, tanks, a water tower, a train wagon, street lights | Sketchfab | CC-BY, or Sketchfab's standard licence (personal use) | `tools/fetch_bench_sketchfab.py` (needs an API token, see below) |
| ~30 sound packs (sea, wind, rain, thunder, gulls, cannons, wood and metal, fire, crowds, steps) and 8 music tracks | OpenGameArt | CC0 (each page is checked to say so) | `tools/fetch_bench_audio.py` |

**Sketchfab.** Downloads need a free account's API token, kept in `~/.sketchfab_token` (never in the repository, never printed). The fetch tool refuses licences that forbid changes, records the author, licence and
address of every model in `games/bench/assets/sketchfab/LICENSES.md`, and waits out the rate limit. The models are for personal use on this machine (CC-BY asks for credit if the benchmark is ever shown), and must not
be uploaded: that is why the assets are not in the repository. `tools/shrink_bench_textures.py` caps their pictures (2048, and 4096 for the ruin: it came with fifteen of 8192 by 8192, 5.4 GB), and
`tools/measure_bench_models.py` writes `games/bench/game/ModelBounds.inc` (the size of every model, which comes in metres, millimetres or feet) so that the benchmark puts each at its real size on the ground.

The lists are `tools/bench_assets.json`. The fetch scripts keep what is there, check sizes and checksums, and write `games/bench/assets/LICENSES.md` and `games/bench/assets/audio/LICENSES.md` (every asset,
its author and source). Only CC0 is used: no attribution is needed, and nothing is under a licence that restricts a commercial game. Two things went wrong on the way and are handled: one CDN file arrived truncated
(the script retries with another address), and one OpenGameArt track mixes CC0 with other licences (the script skips such pages).

## Steps

| Step | What | State |
|---|---|---|
| 20.1 | The skeleton: options, runner, presets, camera paths, statistics, results, scoring; the first scene (preview) on the real assets; the asset fetch tools | **done** |
| 20.2 | The harbour kit: every asset loaded and checked on the GPU, materials and lights set, the world (quay, water stand-in, ships, fort) | **done** |
| 20.2b | A loading screen with a progress bar (the world is made in steps, one a frame), the sea with waves and floating ships | **done** |
| 20.2c | The Drowned Docks: realistic buildings, cranes, containers, vehicles and street furniture from Sketchfab and Poly Haven, night lighting, fires and street lamps | **done** (rain and mist come with the Storm scene) |
| 20.2d | The dense street: sidewalks, curbs, road with markings, a building frontage, cars, benches, bins, meters, litter, weeds, lamps and lit windows (about 2,000 props) | **done** (first pass: lighting and facing tuned by eye) |
| 20.3 | Avalanche (6,000 crates, 120 steps/s) and Patrol (64 guards and 16 drones with sweeps, rays and overlaps among a few hundred static colliders) | **done** |
| 20.4 | The docks scene (geometry and lighting) | **done** with 20.2d |
| 20.5 | Storm (200,000 rain particles, mist, lightning) and Finale (street, storm, collapse and patrol at once) | **done** |
| 20.6 | Calibration: `tools/calibrate_bench.py` runs the benchmark three times at the reference settings and writes the medians to `References.inc`; this machine scores 10,000 | **done** |
| 20.7 | The stress ramp (`--stress`: the scenes are run at rising load until one is twice as slow as its reference, and the report says what limited it), tests, the baseline in `tools/baselines/phase20` | **done** (decision: "twice the reference" rather than "33 ms": the reference scenes are already above 33 ms on this machine) |

## The loading screen and the sea (step 20.2b)

The world is made as a list of labelled steps (`BuildPlan`); the runner does one step a frame and draws a loading screen on the canvas (the title, the scene, a bar that fills by the weight of the steps done, what
is being made, and the machine and choices of the run). The frames of warm-up stay under the screen at 100%, so the first measured frame is the first one the viewer sees. Before this the window was a grey frame for four seconds.

The sea is a sum of twelve Gerstner waves (128 m down to 9 m) that repeats over a 128 m patch and over a 4 s period, so 49 patches tile it without a seam and 120 meshes of one patch loop without a jump. The ships
float: they take the height of the waves at their place and lean with the surface. It costs about 3 ms of GPU more than the flat sea (a frame of 19.6 ms became 23 ms: the 49 tiles are 900,000 triangles, drawn again in each
shadow cascade) and 80 MB of meshes, and makes the building 0.3 s longer.

## What the docks cost (step 20.2c)

The Drowned Docks as they are (sea with waves, ground, buildings, cranes, 60 or so containers, vehicles, props, wrecks, 13 street lamps, 6 fires and 2 searchlights), `ultra`, 1080p, release, Apple M4 Pro:

| | |
|---|---|
| Frame | **16.3 ms** (1% low 46 fps), GPU 15.3 ms: the GPU is the limit |
| Where the GPU goes (median ms of 14.9) | Scene 6.7, Shadows 3.0, Depth 2.4, Global illumination 0.6, Depth of field 0.5, Reflections 0.4, Ambient occlusion 0.3, Temporal AA 0.2 |
| What is drawn | 933 draw calls, 7.8 million triangles |
| Memory | **8.1 GB of GPU memory, of it 7.4 GB of textures** and 243 MB of meshes; the program 0.9 GB |
| Making it | 12.4 s (reading and decoding about 3 GB of files before the first frame) |

## What the cove cost (step 20.2, the first world)

The whole cove (sea, quay, 70 houses, 8 pier sections, 4 ships, the fort, 3 cliffs and 14 rocks, 260 props, 8 cannons, about 90 lanterns with their lights, fog, moon and a 4k sky), `ultra`, 1080p, release,
Apple M4 Pro, CPU 10 threads. 20 seconds of camera path:

| | |
|---|---|
| Frame | **19.6 ms** (1% low 39 fps), GPU 18.9 ms: **the GPU is the limit**, the CPU records a frame in 0.2 ms |
| Where the GPU goes (median ms of 21) | Shadows 8.2, Scene 6.7, Depth 3.1, Depth of field 0.6, Global illumination 0.6, Reflections 0.4, Ambient occlusion 0.4, Temporal AA 0.2, Motion blur 0.15 |
| What is drawn | 252 draw calls, **10.9 million triangles** |
| Memory | **3.2 GB** of GPU memory, of it 2.6 GB of textures and 175 MB of meshes; the program 0.8 GB |
| Making it | 3.8 s to load and place everything (the files are read and decoded before the first frame) |

## Findings

What the benchmark showed about the engine. **To be fixed after the benchmark**, in the order of what costs most; each says where it was found and what was done instead.

| # | Found in | Finding | Effect on the benchmark | Workaround in the benchmark |
|---|---|---|---|---|
| 1 | 20.1 | **The physics follows real time and cannot be stepped once per frame.** `FrameLoop` takes as many fixed steps as the elapsed time asks (at most `maxFixedSteps`); there is no mode where a frame is exactly one step, or a step of a chosen length whatever the frame took. | The physics scene cannot be bit-for-bit the same in every run, and on a slow machine the simulation slows down instead of taking longer. | The graphics scenes use a clock of one sixtieth of a second a frame; the physics scene uses real time and is scored by the **cost of a step** (total step time over the number of steps). |
| 2 | 20.1 | **No render resolution of its own.** The picture is the size of the window's pixels. On a Retina screen a window of `W` screen units is `2W` pixels, and a window cannot be bigger than the screen, so a resolution cannot be chosen exactly (4k on a 1080p-unit screen does not fit windowed). | `--resolution` can only be honoured where the display allows it. | The window is sized in screen units from the content scale, and the real pixel size is reported and written to the results. Borderless and fullscreen use the whole display. |
| 3 | 20.1, 20.2b | **No water.** There is no water surface (reflection, refraction, waves, foam), so ships float in the air above a plain floor. | A harbour with no sea is the biggest hole in the look of the demo. | A sea made of a loop of animated meshes (finding 10) with the reflections of the screen: Gerstner waves, 120 moments of a 4 second loop, 49 tiles of 128 m, ships that float on them. No foam, depth colour or refraction (finding 11). |
| 4 | 20.1 | **No skeletal animation.** Rigged models (the rat, characters) load as static meshes. | Characters can only slide and turn, not walk. | Characters are rigid models that move along paths. |
| 5 | 20.1, measured 20.2 | **(fixed for ASTC in 21.1) No compressed textures.** The 2k and 4k textures are decoded to 8-bit RGBA with mips: a model with three 2k maps is about 64 MB of GPU memory. | **The cove holds 2.6 GB of textures** (3.2 GB of GPU memory in all) with 1k and 2k maps: a machine with 8 GB would not hold the world at 4k textures. | 1k textures for small props, 2k for hero models and ground. |
| 6 | 20.1 | **The sky is the background and cannot be dimmed or blurred apart from the lighting.** The HDR that lights the scene is also drawn behind it, so a street-scene sky (golden_bay) shows a street. | The backdrop must be an HDR whose picture is the wanted background. | Skies chosen for their pictures (stars, sea), not only their light. |

Findings are numbered as they are found and never renumbered. Measurements that turn out to be bottlenecks (draw call counts, CPU time of recording, memory) are added from 20.2 on, with the numbers.
| 7 | 20.2 | **(fixed in 22: levels of detail with a dithered cross-fade) No level of detail.** The cliffs and rocks are photoscans of 1 to 2.9 million triangles each, drawn whole in every pass: the four cascades of the sun's shadow, the depth pass and the scene. The cove is 10.9 million triangles. | **Shadows cost 8.2 ms of 19.6, the scene 6.7 and the depth pass 3.1**, mostly for those few meshes far away, where a few thousand triangles would look the same. | Left as they are: this is the stress the benchmark is meant to apply. Measured here so that LOD (phase 22) can be judged against it. |
| 8 | 20.2 | **The reflections are not filtered over frames.** The reflection pass jitters its rays in a 4 by 4 pattern and is added to the picture after the temporal anti-aliasing, so the temporal filter never averages it. | A dotted pattern shows on the sea, where reflections are the whole look of the surface (visible in the screenshots of the cove). | None: the sea is a reflective plane (finding 3); a real water surface would not use this. |
| 9 | 20.2 | **Loading is synchronous in the benchmark and takes 3.8 s for 1.3 GB of files**, on the thread that draws. The engine can load in the background (`loadModelAsync`), the benchmark does not use it yet. | No effect on the score (loading is before the measured frames) but a visible stall at the start of each scene. | To be moved to background loading with a loading screen in 20.7, if it can be done without changing the engine. |
| 10 | 20.2b | **A mesh cannot be changed once it is made**, and there is no vertex animation: no way to move the vertices of a mesh each frame, from the CPU or in a shader. | The waves cannot be simulated: they are pre-made as 120 meshes of one patch (80 MB) and the tiles are switched between them every frame. Every moving surface (water, flags, sails, cloth, grass) has the same problem. | The loop of keyframe meshes, made so that the patch repeats over its size and over the loop. |
| 11 | 20.2b | **No custom shaders and no vertex colours**, so water cannot have foam on its crests, a colour that deepens with depth, refraction, or caustics. | The sea is a dark reflective surface: good with the lanterns and the sky in it, flat in daylight. | None. |
| 12 | 20.2b | **No way to draw between the steps of a load without a frame.** Loading is made of steps that the benchmark does one a frame, so the longest step (a 2 million triangle cliff, about 0.4 s) freezes the bar for that long. | The loading screen moves but in jumps. | Steps are small (one ship, a batch of props, 10 wave keyframes); the engine's background loading (`loadModelAsync`) is the real answer (finding 9). |
| 13 | 20.2c | **(fixed in 21.1: 1.8 GB) Textures are 7.4 GB in the docks, after the pictures were cut to 2048 (4096 for the ruin).** With no compressed formats and no way to load a texture smaller than the file, every picture is kept as 4 bytes a pixel, plus a third more for its mip levels: a 4096 by 4096 picture is 89 MB. | The benchmark needs a machine with a lot of memory (the M4 Pro has it): a 16 GB machine could not hold `ultra`. The lower presets do not help yet, because they do not change the textures. | The textures are capped on disk by a tool. A `textureQuality` setting that loads the pictures smaller, and block compression (BC7/ASTC), are what would let the presets scale. |
| 14 | 20.2c | **Line and point primitives in a glTF are skipped** ("glTF: skipping a primitive that is not a triangle list"): the cables of the electric poles are lost. | A few models are less complete (wires). | None. |
| 15 | 20.2c | **The sky is the light and the background at once**, and its brightness is one number: a night scene needs the sky dark for the light and for the backdrop, so the moon and the lamps do all the work, and a bright star-field behind a dark city cannot be had (finding 6). | The docks are lit by their lamps, fires and a moon; the sky at 16% looks like cloud. | The sky is chosen for its colour and dimmed. |
| 16 | 20.2c | **(fixed in 21.1: 2.9 s) Loading 3 GB of files takes 12 s on the drawing thread**, in steps: one step (the ruin: fifteen pictures of 4096 by 4096) takes about 1.5 s of that, with the loading bar still. | The loading screen moves in jumps. | The steps are as small as the files allow. |
| 17 | 20.2c | **No parallax, tessellation or displacement**, so surfaces have no depth beyond a normal map: roads, cobbles, brick walls look flat up close, though the downloaded materials carry displacement maps. | The road and the walls look flat. Doing the displacement on the CPU into meshes was refused (the rule above). | None: a plain material with its normal and occlusion maps. |
| 18 | 20.2c | **No decals**, no way to blend materials across a surface (no vertex colours, no masks), and no per-instance variation of colour. | No cracks, stains, puddles' edges, graffiti, moss or dirt that varies along a wall; every instance of a model is identical. | Thin alpha quads for the few things that must be there (puddles are reflective planes). |
| 19 | 20.2c | **No shadows from point and spot lights.** The lamps, fires and searchlights light the scene but throw no shadows. | A lit street without lamp shadows looks flat and floating. | None. |

| 20 | 20.2d | **No smooth level of detail and no texture streaming.** The dense street places about two thousand props and a dozen buildings, each at full detail and full texture size wherever they are; a prop 150 m away costs what one at 3 m costs. Frame time of the docks went from 16 ms to about 50 ms with the street. | Draw calls, shadows (four cascades) and memory all grow with every prop. A level of detail that cross-fades between meshes, and textures that load only the size the screen needs, would give most of this back. | Left as is: the street is the stress. First candidates of the engine work after the benchmark, with compressed textures (finding 13). |
| 21 | 20.2d | **The models say nothing of which way they face**, and some are measured wrong (`old_industrial_building` has bounds of 1100 by 3400 units and was dropped). Placing a building along a street needs its front, its long side and its real size by hand. | Each building's turn was tuned by looking at pictures. | The tool measures the sizes; the facing is in the table of `Street.cpp`. |
| 22 | 20.3 | **(partly fixed in 23.1a: `move` looks only at what it can reach, the patrol went from 28.9 to 8.3 ms; the rest, a real index, is 23.1) Physics queries and `move` are linear in the number of colliders and run on one thread.** Every ray, overlap and move tests every collider (docs/physics.md says so). 64 guards and 16 drones among 100 colliders already take 15 ms of CPU a frame; 400 walkers took seconds. | The Patrol is small on purpose (80 walkers) and the Avalanche asks only 12 questions a frame. A real game with a crowd could not do this. | None: sized so a frame stays under 50 ms. After the benchmark: a spatial index (grid or BVH) for the query side and the character sweeps, then threads. |
| 23 | 20.5 | **Rain is a cone of billboards from a point.** An emitter sprays in a cone from one place; there is no box or sheet emitter, no stretched (velocity-aligned) particle, no collision with the scene, and no splashes. Rain looks like snow dots. | Eight emitters 46 m up make a rain that is thick in the middle of each cone and absent elsewhere; no streaks, no ripples on the road. | Many emitters side by side, with a slight wind. After the benchmark: area emitters, velocity-stretched quads, depth-buffer collision, GPU simulation. |
| 24 | 20.5 | **Particles are worked out on the CPU, on one thread** ("Collect particles"): 200,000 alive cost 14 ms a frame, 480,000 cost 34 ms, before the GPU starts. | The rain is capped at 200,000 at `ultra`; the frame is CPU plus GPU in series. | None. After the benchmark: compute shaders for particles (finding 11 asks for compute anyway). |
| 25 | 20.3 | **A body count above about 12,000 awake is too much for real time**: 40,000 crates cost 38 ms a step (at 240 steps a second the simulation ran at a tenth of real time), 12,000 cost 9 ms. | `ultra` is 6,000 crates at 120 steps a second (4.2 ms a step): the most that stays smooth. | The count is chosen by the preset. Jolt can sleep what is at rest; the stacks stay awake while they are settling, so a larger scene wants islands that sleep sooner. |
| 26 | 20.2d | **(fixed in 22: 39 ms to 22 ms) The frame doubled when the street was added** (16 ms to 38 ms at 1080p `ultra`: 10 million triangles, 250 to 1,900 draw calls depending on the view): the scanned props (a bench is 100,000 triangles, a rubble pile 160,000) are drawn whole in every shadow cascade. Same root as finding 7 (no LOD) and 13 (textures). | This is the stress the benchmark is meant to apply, but the street is now GPU-bound at about 25 fps. | None. After the benchmark: LOD with cross-fades, a mesh-simplification step in the asset tool, and a per-object distance cutoff for the shadow cascades. |
| 27 | 20.2d | **No spatial or per-instance information about what a model faces.** A building's front, its long side and its real size have to be found by hand; some downloads have bounds of thousands of units (a scene exported with its ground). | Each building's turn is a guess tuned by pictures; one model was dropped. | `ModelBounds.inc` from the measuring tool, `Street.cpp` turns the long side along the street. A later asset tool should store a "front" in a sidecar file. |
| 28 | #32 (facades and floating props), 2026-11-29 | **The two "modular facade" models are kits, not buildings.** `modular_factory_facade` and `modular_urban_apartments_facade` hold 100 to 150 pieces (walls, windows, doors, cornices, bases) laid out in rows with a metre of space between them for choosing: drawn as one thing they are a scatter of floating windows and wall pieces, with gaps where the trim was meant to go. Found with `world.get` and `capture.frame` of Zoom on the running docks. | The back row and the two side buildings are now whole buildings of the street's own list (`speicher_leipzig`, `soviet_apartment`, `ruin_polygraphenwerk`, `postwar_residential`, `apartment_complex`), fitted by the same function as the front row. Docks frame time unchanged (20.1 ms before, 19.9 to 20.5 after, release, 1080p). Assembling a real facade from the kit is a content job, not done. |

### After phase 21.1 (compressed textures), 2026-11-28

`lens_texcompress` was run over the benchmark's 1,409 pictures (about 40 minutes on 10 cores): 17.9 GB of textures as pixels became 3.6 GB of ASTC blocks (5.0 times less; the colour maps are 6x6 blocks, the rest 4x4). The docks,
`ultra`, 1080p: **textures 9.1 GB to 1.8 GB, GPU memory 10.0 GB to 2.7 GB, building the world 15 s to 2.9 s** (no decoding: the files are read as they are), frame time unchanged (36.7 ms of GPU). Findings 5 (no compressed
textures), 13 (7.4 GB of textures) and 16 (12 s of loading) are **fixed for ASTC** (the colour of the pictures looks the same by eye; the street got its lit shop front back after the fix to the dark scene). What is left of them: BC7
for GPUs without ASTC (with the second backend), and streaming (phase 21.3, deferred: nothing needs it now that the whole world is 2.7 GB).

### After phase 22 (levels of detail), 2026-11-28

`lens_meshlod` made the levels for the 156 models (12 s). The docks, `ultra`, 1080p: **frame 39.1 ms to 23.5 ms** (GPU 36.8 to 21.1), triangles 27.6 million to 5.6 million, the picture the same by eye; the dithered cross-fade costs
about 1.2 ms of that. The scores of a full run are now above 10,000 against the phase 20 reference, which was not recalibrated on purpose.
