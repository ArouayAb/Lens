# The benchmark (Phase 20)

`games/bench` (`lens_bench`) is a game built on the public API, like Collector. It runs a demo, in the manner of 3DMark, that uses every feature of the engine, measures it, and scores it. This page is the plan, how
to run it, and **the findings**: what the benchmark showed about the engine. **The engine is not changed during Phase 20**: a bottleneck, a missing feature or a bug found while building the benchmark is written
down here (and worked around inside the benchmark if it can be), and fixed after the benchmark is done.

## What was decided (2026-11-28)

* Push the engine and the machine to the limit: the physics scene uses everything that loads the CPU (as many bodies as the engine holds, every thread, characters, queries, events, sounds, particles, entities), the
  graphics scenes use every graphics feature at its best, and the visuals are as good as they can be made.
* **Real assets**, not generated ones: models, materials, skies and sounds downloaded from free CC0 sources (below).
* A **coherent demo**, not unrelated tests: one world told in scenes.
* **Resolution** `720p`, `1080p`, `1440p` or `4k` and **window mode** `windowed`, `borderless` or `fullscreen` are chosen on the command line, and every result says what it was run at.
* **Calibration:** the reference is **this machine** (Apple M4 Pro) at the `ultra` preset and 1080p, with the best-looking and smoothest physics it can run. That run scores **10,000** in every scene and overall.
  A faster machine scores more, a slower one less. Scores only compare between runs of the same preset and resolution.
* Downloads are allowed; how the assets reach the repository is decided later (they are git-ignored now).

## The world: Smugglers' Cove

A harbour town at night, built from what the free libraries have in a matching style (Poly Haven's *Smuggler's Cove* and *Hidden Alley* collections): tall ships at a wooden pier, a stone fort, cannons, barrels
and crates, lanterns, fog over the water, cobbled quays, rain. The scenes are acts of one demo (the camera follows authored paths, with cuts):

| Scene | What it is | What it loads | Score from |
|---|---|---|---|
| **Avalanche** | a stack of crates and barrels on the pier gives way, and spills across the quay | tens of thousands of rigid bodies, every thread, collision events driving sounds and particles, characters, raycasts, entities | physics step time |
| **Harbour** | a flight over the town, the cove and the ships | hundreds of lanterns (point and spot lights), cascaded shadows, light probes, fog, 1–2 million triangle rocks and cliffs, instanced everything | GPU frame time |
| **Patrol** | guards and boats on routes through the town | thousands of raycasts and sweeps a frame, many moving characters, many scripted entities | frame time (CPU) |
| **Storm** | the cove in a storm: rain, mist, glass, fire | particles by the 100,000, glass and blended things, big textures, the whole post chain | GPU frame time |
| **Finale** | everything above at once | all of it | frame time |

The scene `preview` (a ship at the pier) exists to prove the pipeline and is replaced by the real scenes.

## How to run

```sh
python3 tools/fetch_bench_assets.py && python3 tools/fetch_bench_audio.py      # once: ~1.3 GB into games/bench/assets (git-ignored)
build-release/games/bench/lens_bench                                           # 1080p, windowed, ultra, every scene
build-release/games/bench/lens_bench --resolution 4k --window borderless --results run.json
build-release/games/bench/lens_bench --scene preview --quick                   # a few seconds, to try things: no score
```

Options: `--resolution 720p|1080p|1440p|4k`, `--window windowed|borderless|fullscreen`, `--preset low|medium|high|ultra`, `--scene a,b|all`, `--seconds N`, `--quick`, `--results FILE`,
`--profile-dir DIR`, `--seed N`, `--assets DIR`, and the options of every Lens program (`--help`). Measure with a **release build**, on AC power, with nothing else running: the machine's state moves timings.

A window is needed (the renderer exists only with one). On a Retina screen the window is made in screen units, so the benchmark asks for the size that gives the pixels that were chosen; where the screen is not big
enough it says what size the picture really was, and writes it in the results.

## The assets

| What | Source | Licence | Fetched by |
|---|---|---|---|
| 44 models (ships, pier, fort, cannon, barrels, crates, lanterns, rocks, plants, ...) at 1k or 2k textures | Poly Haven | CC0 | `tools/fetch_bench_assets.py` |
| 6 night and twilight skies (4k HDR) | Poly Haven | CC0 | the same |
| 20 PBR materials (colour, normal, roughness-metal-occlusion; 2k) | Poly Haven | CC0 | the same |
| ~30 sound packs (sea, wind, rain, thunder, gulls, cannons, wood and metal, fire, crowds, steps) and 8 music tracks | OpenGameArt | CC0 (each page is checked to say so) | `tools/fetch_bench_audio.py` |

The lists are `tools/bench_assets.json`. The fetch scripts keep what is there, check sizes and checksums, and write `games/bench/assets/LICENSES.md` and `games/bench/assets/audio/LICENSES.md` (every asset,
its author and source). Only CC0 is used: no attribution is needed, and nothing is under a licence that restricts a commercial game. Two things went wrong on the way and are handled: one CDN file arrived truncated
(the script retries with another address), and one OpenGameArt track mixes CC0 with other licences (the script skips such pages).

## Steps

| Step | What | State |
|---|---|---|
| 20.1 | The skeleton: options, runner, presets, camera paths, statistics, results, scoring; the first scene (preview) on the real assets; the asset fetch tools | **done** |
| 20.2 | The harbour kit: every asset loaded and checked on the GPU, materials and lights set, the world (quay, water stand-in, ships, fort) | |
| 20.3 | Avalanche and Patrol (the CPU scenes), each profiled until the CPU is the limit | |
| 20.4 | Harbour (geometry and lighting) | |
| 20.5 | Storm (fill rate and the post chain) and Finale | |
| 20.6 | Calibration: the reference run, the weights, the 10,000, the JSON and table | |
| 20.7 | The stress ramp (adds load until a frame passes 33 ms and says what broke), tests, baselines in `tools/baselines/phase20` | |

## Findings

What the benchmark showed about the engine. **To be fixed after the benchmark**, in the order of what costs most; each says where it was found and what was done instead.

| # | Found in | Finding | Effect on the benchmark | Workaround in the benchmark |
|---|---|---|---|---|
| 1 | 20.1 | **The physics follows real time and cannot be stepped once per frame.** `FrameLoop` takes as many fixed steps as the elapsed time asks (at most `maxFixedSteps`); there is no mode where a frame is exactly one step, or a step of a chosen length whatever the frame took. | The physics scene cannot be bit-for-bit the same in every run, and on a slow machine the simulation slows down instead of taking longer. | The graphics scenes use a clock of one sixtieth of a second a frame; the physics scene uses real time and is scored by the **cost of a step** (total step time over the number of steps). |
| 2 | 20.1 | **No render resolution of its own.** The picture is the size of the window's pixels. On a Retina screen a window of `W` screen units is `2W` pixels, and a window cannot be bigger than the screen, so a resolution cannot be chosen exactly (4k on a 1080p-unit screen does not fit windowed). | `--resolution` can only be honoured where the display allows it. | The window is sized in screen units from the content scale, and the real pixel size is reported and written to the results. Borderless and fullscreen use the whole display. |
| 3 | 20.1 | **No water.** There is no water surface (reflection, refraction, waves, foam), so ships float in the air above a plain floor. | A harbour with no sea is the biggest hole in the look of the demo. | Dark glass-like planes with a normal map and fog until water exists. |
| 4 | 20.1 | **No skeletal animation.** Rigged models (the rat, characters) load as static meshes. | Characters can only slide and turn, not walk. | Characters are rigid models that move along paths. |
| 5 | 20.1 | **No compressed textures.** The 2k and 4k textures are decoded to 8-bit RGBA with mips: a model with three 2k maps is about 64 MB of GPU memory. | A scene with dozens of hero models costs gigabytes, which limits how good the textures can be. | 1k textures for small props, 2k for hero models and ground. Measured in 20.2. |
| 6 | 20.1 | **The sky is the background and cannot be dimmed or blurred apart from the lighting.** The HDR that lights the scene is also drawn behind it, so a street-scene sky (golden_bay) shows a street. | The backdrop must be an HDR whose picture is the wanted background. | Skies chosen for their pictures (stars, sea), not only their light. |

Findings are numbered as they are found and never renumbered. Measurements that turn out to be bottlenecks (draw call counts, CPU time of recording, memory) are added from 20.2 on, with the numbers.
