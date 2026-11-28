# Phase 20 baseline: the benchmark on the reference machine

`bench_ultra_1080p_m4pro.json` is a full run of `lens_bench` (ultra, 1080p, windowed, release, Apple M4 Pro, 10 threads, on AC power) right after the calibration
(`tools/calibrate_bench.py`, which wrote `games/bench/logic/References.inc`). The scores are around 10,000 by construction (overall 10,283 for this run: the machine's own spread is a few percent).
Compare a later run with the same preset and resolution: `build-release/games/bench/lens_bench --results run.json`, then the `measured` of each scene against this file's.
The engine's work after the benchmark (docs/roadmap.md, phases 21 to 25) is judged by these numbers.
