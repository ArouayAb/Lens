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
* **The limit** is `--max-regress PERCENT` (10 by default), and a time that moved by less than `--min-change-ms` (0.05) is noise whatever its share is.
* A change of **settings, GPU or backend** is noted. The numbers of two such runs are not comparable, and you will see it. Settings under `developer` (the profiler is on, the overlay is shown) are not
  counted: they are not what is measured.

## How much two identical runs differ

This is why the limit is 10%, and why runs are long. On the machine the baselines were made on (an Apple M4 Pro, a window of 1280x720, release build), `lens_stress` with 1000 cubes was recorded five
times, with nothing changed:

| Run | Frames (after warm-up) | Average | Median | 1% low | GPU |
|---|---|---|---|---|---|
| short a | 600 (120) | 3.87 ms | 2.87 | 14.8 | 2.48 |
| short b | 600 (120) | 3.94 | 2.80 | 16.4 | 2.56 |
| c | 1500 (300) | 3.90 | 2.87 | 15.6 | 2.51 |
| d | 1500 (300) | 3.95 | 2.87 | 15.5 | 2.56 |
| e | 1500 (300) | 3.92 | 2.92 | 15.0 | 2.48 |

* The **average varies by about 2%** between identical runs, the median by about 1%, the GPU time by about 3%, and the 1% low by about 5% (14.8 to 16.4 ms: it is the display, see below). The 5000-cube
  scene is the same: three runs, the average within 2.6% of each other.
* So **a change of more than about 5% on the average is real**, and the default limit of 10% leaves room beyond that. Changes smaller than a few percent need several runs of each side, or a number that the
  change should move (a scope, a stage, `drawCalls`) instead of the frame time.
* **The frames before the warm-up count are skipped**: do not record the start of a program. A warm-up of 120 frames was enough here; 300 is what the baselines use.
* **Draw calls, triangles and memory are exact**: they do not vary at all.

### A lesson about noise

The first version of this table said that identical runs differed by 19% (short runs) and about 7% (long ones). That was **not the machine**: it was the engine. The rigid-body world then had two bugs
that made a tumbling body forget its speed (see "Two bugs the stress scene found" in `docs/poc-decisions.md`): bodies never went to sleep, some fell through the floor, and every run did a different amount
of physics work. With those fixed the same measurement varies by 2%. When a measurement is noisy, check that the thing measured is the same thing each time before blaming the machine.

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

What they show about the engine today (1000 cubes): a frame takes about 3.9 ms on average and 2.9 ms in the middle; a **draw call for every entity** (1305 draws for 1305 entities, 5605 for 5000 cubes), no culling,
no instancing; and the "Scene" pass is what costs most, which is what phase 16 changes. Compare a new run with them with the command above: the **draw calls, triangles and memory are exact**
(they do not vary), so a change in them is real; the times vary by about 2% from run to run, as the table says.

### How far the scene goes today

`--cubes` has no limit of its own (it is the number of entities: 500,000 take 0.06 s and 74 MB to make without a window). What limits it is the frame time, and it grows in a straight line, because every
cube is a draw call and nothing is culled. One short run each (30 frames of warm-up, 90 recorded, 16 lights, no bodies, the same machine and settings as the baselines), so these are about, not exact:

| Cubes | Frame | | Draw calls | Triangles | CPU recording | GPU | Process memory |
|---|---|---|---|---|---|---|---|
| 1,000 (the baseline, with 300 bodies) | 3.9 ms | 255 fps | 1,305 | 15,660 | 0.3 ms | 2.5 ms | 114 MB |
| 20,000 | 13.7 ms | 73 fps | 20,005 | 240,060 | 3.7 ms | 4.6 ms | 197 MB |
| 50,000 | 30.0 ms | 33 fps | 50,005 | 600,060 | 9.4 ms | 8.5 ms | 267 MB |
| 100,000 | 57.0 ms | 18 fps | 100,005 | 1,200,060 | 18.9 ms | 14.6 ms | 406 MB |

About half a millisecond per thousand cubes. The other limits: **`--bodies` at most 4000** (the physics holds 4096 bodies), and **lights beyond 16 are made but not drawn** (the engine draws the 16 nearest the camera).
These are the numbers that phase 17 (culling and instancing) is meant to move.

A baseline is only good for the machine it was made on (the tool says so when the GPU differs). When you work on another machine, record your own first, on the commit before the change.
