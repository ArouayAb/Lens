# Profiling: finding where the time goes, and telling whether a change helped

How to measure Lens, and how to compare two measurements. The tools themselves are described in [chapter 13 of the guide](guide/13-debugging-and-testing.md) (scoped timers, the overlay,
the history and hitches, recording a run); this page is how to use them together.

## The loop

1. **Record** a run of the program, with settings you can write down: `--profile-out DIR --profile-warmup N --profile-frames N`.
2. **Look**: the overlay (F3, then F4 for the pages) while it runs; `summary.json` for the numbers, `frames.csv` for every frame, `trace.json` in <https://ui.perfetto.dev> for the timeline.
3. **Change** one thing.
4. **Record again** with the same options, and **compare**: `lens_profile_compare before after`.

Profiles are saved wherever you say. The examples write into `runs/`, which git ignores: a profile belongs to one machine and one moment. Only baselines (below) are committed.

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
| `--lights N` | moving point lights (16; the engine draws the 16 nearest the camera) |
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
* **Gated numbers** are the ones that can fail it: by default `frameMs.average` and `frameMs.onePercentLow` (`--gate NAME,NAME` for others, by their name in the table). The rest is shown,
  with "worse" and "better" beside a change over the limit, but never fails it.
* **The limit** is `--max-regress PERCENT` (15 by default), and a time that moved by less than `--min-change-ms` (0.05) is noise whatever its share is.
* A change of **settings, GPU or backend** is noted. The numbers of two such runs are not comparable, and you will see it. Settings under `developer` (the profiler is on, the overlay is shown) are not
  counted: they are not what is measured.

## How much two identical runs differ

This is why the limit is 15%, and why runs are long. On the machine the baselines were made on (an Apple M4 Pro, a window of 1280x720, release build), `lens_stress` with 1000 cubes was recorded five
times, with nothing changed:

| Run | Frames (after warm-up) | Average | Median | 1% low | GPU |
|---|---|---|---|---|---|
| a | 600 (120) | 5.67 ms | 4.64 | 17.1 | 3.51 |
| b | 600 (120) | 4.58 | 3.32 | 16.5 | 3.00 |
| c | 1500 (300) | 4.14 | 2.96 | 15.6 | 2.75 |
| d | 1500 (300) | 4.72 | 3.25 | 15.7 | 3.09 |
| e | 1500 (300) | 4.33 | 3.17 | 15.3 | 2.83 |

* The two short runs differ by 19% on the average and 28% on the median: the machine had not settled (clocks, the first frames after a start). With **300 frames of warm-up and 1500 recorded**
  the average varied by about ±7%, the median by about ±5% and the 1% low by about ±2%.
* So **a change smaller than about 10% on the average cannot be seen in a single run**. To see a small change, record several runs of each and compare their medians, or find the number that
  the change should move (a scope, a stage, `drawCalls`) instead of the frame time.
* The 5000-cube scene is noisier still (the median of three runs went from 5.5 ms to 9.1 ms), which looks like the GPU changing its power state.
* **The frames before the warm-up count are skipped**: do not record the start of a program.

### The spikes of the 1% low

The 1% low is 15 ms against a median of 3 ms: about one frame in twenty takes ten milliseconds more. The profiler shows where: in **"Acquire image" and "Present"**, the CPU waiting for the GPU or for the
display, and not in any of the engine's own work. That is the composited window of macOS that the roadmap already notes (uneven frame times in a window, flat ones in native full screen). It means that
for windowed runs on macOS the 1% low says more about the display than about the engine, and the average, the stages and the scopes are the numbers to trust.

## Baselines

`tools/baselines/phase15/` holds the numbers of the engine before the work on speed (phases 16 to 18 of the roadmap): the `summary.json` of `lens_stress` in two sizes, each **the middle of three
runs** (by average frame time), recorded on the release build:

```sh
build-release/lens_stress --cubes 1000 --lights 16 --bodies 300 --profile-out runs/stress-1k --profile-warmup 300 --profile-frames 1500
build-release/lens_stress --cubes 5000 --lights 32 --bodies 600 --profile-out runs/stress-5k --profile-warmup 300 --profile-frames 1500
```

What they show about the engine today (1000 cubes): a frame takes about 4.3 ms on average and 3.2 ms in the middle; a **draw call for every entity** (1305 draws for 1305 entities, 5605 for 5000 cubes), no culling,
no instancing; and the "Scene" pass is what costs most, which is what phase 16 changes. Compare a new run with them with the command above: the **draw calls, triangles and memory are exact**
(they do not vary), so a change in them is real; the times are as noisy as the table says.

A baseline is only good for the machine it was made on (the tool says so when the GPU differs). When you work on another machine, record your own first, on the commit before the change.
