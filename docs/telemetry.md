# Telemetry

One subsystem for what the engine can tell about itself while it runs. Code: `internal/engine/telemetry/`. (The design and its reasons are in the tickets: epic #173, this core #174, decision #156. This page is how to use what exists.)

## Three kinds of signal, one set of topics

| Kind | Macro | What it is |
|---|---|---|
| span | `LENS_SPAN(topic)` | a timed scope; nests; the rest of the block |
| metric | `LENS_METRIC(topic, value)` | one number for the frame; `value` is worked out only if the topic is on |
| record | `LENS_RECORD(topic, lambda)` | one subject the engine kept this frame; the lambda returns a `RecordFields` (a subject and four floats) and runs only if the topic is on |

A topic is a name, a kind, an owner and a **level**. It is made once, at start-up, and the code keeps the reference:

```cpp
Topic& lightsKept = telemetry.topics().add({"lights.kept", SignalKind::Record, "lighting", TelemetryMode::Deep, /*escalates*/ true});
...
for (const Light& light : kept) LENS_RECORD(lightsKept, [&] { return RecordFields{light.id, {light.distance, 0, 0, 0}}; });
```

Names are printable ASCII, at most 64, with no space at either end (a profiler scope is "Canvas screen"); a duplicate, a bad name, no owner or the level Off throws with the reason. A topic can be made already pinned (`TopicSpec::pinned`), and a span can carry one number with it (`endSpan(token, detail)`).

## Modes

`Off < Armed < Watch < Deep`. The engine has one mode (`Telemetry::setMode`; `ZoomSessionAdapter` sets it from `session.setInspectMode`). A topic runs at the engine's mode when its level is reached, and is Off otherwise, so level says the cost class: **Armed** a number that is free, **Watch** cheap and not growing with the scene, **Deep** costs what was asked for. A topic that is Off costs one branch (`on()`); a metric's value and a record's lambda are not evaluated.

* `pinTopic(name, mode)` fixes one topic by hand (until `unpinTopic`).
* `escalate(K)`: for K frames the topics made with `escalates` run at Deep (a hitch calls it), then go back.
* Every change takes effect at the next `beginFrame`, never in the middle of a frame.

## Store and sinks

The store is one ring of fixed-size signals (48 bytes), sized once from `TelemetryLimits::storeBytes`; nothing is allocated after start-up. The oldest frame is the one overwritten and a frame is kept whole or not at all. A record topic stores **changes** (entered, left, changed) and a full **snapshot** every `snapshotEveryFrames` frames, so replaying from the last snapshot gives the set. A frame with more signals than the ring holds, or a topic with more than 1024 subjects, drops the extra ones and counts them.

A **sink** (`Sink::frameEnded(frame)`) is given each finished frame on the engine's thread; the view is valid during the call, so copy what you keep. `addSink` starts at the next frame, `removeSink` is immediate (a sink may remove itself inside its call). At most 8 sinks.

## The profiler

The profiler (`Engine::profiler()`, `LENS_PROFILE(profiler, "name")`) is a view over the core (#175): a scope is a span on a topic named after it (owner `profiler`, level Armed), registered the first time the name is seen. The topics are pinned to the `developer.profiler` setting, so the inspection mode does not turn the profiler on or off, and a profiler that is off makes no topic and stores nothing. The profiler drives the core's frames (`startFrame` begins one, `finishFrame` ends it) and reads each finished frame back as a sink to make `scopes()`, the history with its hitches and the recording of a run. Names the core refuses (not printable ASCII) and names beyond the 256 topics are not recorded, are counted in `droppedScopes()`, and are said once in the log.

## The statistics

`Engine::stats()` is a view over the core too (#176): each number of `EngineStats` is a metric topic of the owner `stats` (`stage.events`, `draw.calls`, `memory.process`, `physics.stepMs`, `cpu.load`, `frame.time`, ...), made already pinned to Armed, so they do not depend on the inspection mode. A render pass and a part of the GPU frame get theirs by name the first time it is seen (`pass.Scene.drawCalls`, `gpu.Frame`; the names cut to 23 letters, at most 32 of each). `StatsRecorder` emits them at the end of a frame (and the time of the frame at its start), `StatsCollector` reads them back to assemble the struct, and keeps only the window of the last 120 frame times that the average, the lows and the overlay's graph need. The numbers that are asked from the system once a second (memory, CPU load) are emitted when they are asked, and the struct keeps them between. With `collectStats` off nothing is emitted and only the frame counter moves. The table that names each topic and says where its value goes is `statTable` in `StatTopics.cpp`.

## The overlay

The overlay's topics page (the fifth, `developer.overlayPageKey`) is the registry made visible: `OverlaySink` is a sink that keeps the latest figure of every topic (a metric's last value, the time of a topic's spans in the frame, the number of changes a record stored), and the page lists each topic that has been seen by its **label** with its value and **unit** (`TopicSpec::unit` and `label`: `"ms"`, `"B"` or none; the label is the name when empty). A topic that any code registers appears there with no overlay code. `DeveloperTools` adds the sink to the core only while that page is shown, so a hidden overlay, or another page, costs the core nothing (no sink, no call). The other pages are hand-made, because their layout matters (bars against the frame, the tree of scopes, the graph with the hitch marks); they read the profiler and the statistics, which are on the core.

## The record topics and the trace methods

The engine tells of its decisions as records (#8). Where it decides, it calls `LENS_RECORD`; a topic that is Off costs one branch and the lambda does not run. The first topics:

| Topic | Kind, level | What it says |
|---|---|---|
| `lights.kept` | record, Watch | the lights in the 128 that are drawn: the subject is the entity, `values` are `{rank, is a spot light, 0, 0}`; stores a light entering, leaving, or moving in the nearest-first order |
| `lights.candidates`, `lights.keptCount`, `lights.keptImportanceMin`, `lights.droppedImportanceMax` | metric, Watch | how many lights there were and were kept, and how close to the cutoff the choice was (none grows with the scene) |
| `lights.tileMostWanted` | metric, Watch | the most lights that reach one tile of the picture (how many the busiest tile's loop in the shader goes through; a tile holds every light that reaches it) |
| `lights.dropped` | record, Deep | every light left out, with `{importance, distance in metres}` (the first 1024) |
| `cull.drawn` | record, Deep | the things in view (entering and leaving) |
| `lod.level` | record, Deep | the level of detail chosen for each thing, `{level, next level, how much of the next one shows}` |

(`log` is the stream of the log lines, ticket #169, not a record: a line is text.)

The inspection server reads them through four methods, which know no topic by name (a new topic needs no change to the protocol): `trace.topics` (the topics, their kind, owner, label, unit, level and mode), `trace.enable {topics, mode?}` (Armed, Watch, Deep, Off, or Auto to let the engine's mode decide again; takes effect at the next frame), `trace.query {topics?, from?, to?, filter?, limit?}` (the records of frames already gone by, with no subscription: the store holds the last frames up to its byte cap, `TelemetryLimits`) and `trace.subscribe {topics, filter?}` (a `trace` event with the records of each new frame, at most 500). A record is told as `{frame, topic, data}`; `data` of a record is `{change, subject, values}`. The frame numbers are those of `session.state`. Reading is for observers; turning topics on and subscribing are for the controller. **A topic that a client turned on is given back when that client disconnects** (`TracePins`; at the next inspection point, also while the engine is held): it returns to the engine's own mode, or to the pin the engine itself had set (the profiler pins its topics), and a topic the client did not turn on is never touched. `trace.topics` says which topics are `pinned` (somebody set their mode by hand). `ZoomTraceAdapter` (internal/engine/zoom) is the engine's side; `zoom/server/trace` is the server's.

Debugging the lights popping (#16) went like this (it found the cause: the lists of 32 lights a tile of the picture, now masks): `session.setInspectMode Watch`, `trace.enable lights.kept`, step, `trace.query {topics:["lights.kept"], filter:{changes:["entered","left"]}}`; the metrics say how close the cutoff was.

## The frame thumbnail, the analysis and the assertions

A temporal bug (lights popping, flicker) is invisible in one screenshot, and cannot be found afterwards. The thumbnail (#168) makes it findable by reading numbers: every frame, while the metric topic `frame.thumbnail` is on (it runs from Watch, off in Armed), the renderer reduces the scene to a grid of **64 by 36 cells**, one colour each (8-bit sRGB, about 9 KB), and keeps it in a ring of 6 MB (about ten seconds at 60 frames a second; `ThumbnailRing`).

How it is made without ever waiting for the GPU: after the scene is drawn, a small pass (`ThumbnailPass`, shader `thumbnail.frag`) reads the image the tone mapping reads, takes 4 by 4 samples for every cell, puts each through the exposure and the curve, averages them and writes the result as sRGB into a 64 by 36 image; a copy (`CommandList::copyToBuffer`) brings that into a buffer the CPU can read (`MemoryKind::CpuReadable`), one buffer for each frame in flight. The buffer of a frame is read when the target gives the same slot out again at the start of a later frame, which it does only once the GPU has finished the frame (the fence that the target already waits for): so a thumbnail reaches the ring two frames late, and the engine has no wait of its own for it (the null device counts `waitIdle` calls, and a test checks that there are none). The thumbnail is the scene as the tone mapping shows it, **without** the glow, the reflections, the grade, the vignette, the canvas and the overlay. The metric `frame.thumbnail` says the mean brightness of each thumbnail that came back (0 to 1; it is told in the frame that reads it, not the frame it is of). The profile has the scopes `Record thumbnail` and `Thumbnail: collect`, the GPU timings the region `Thumbnail`.

The analysis methods read the ring through `ThumbnailHost` (`ZoomThumbnailAdapter` is the engine's side) and are pure functions of a copy of it (`zoom/server/analyze/Thumbnails.hpp`), run on the engine's thread at the inspection point, only when asked (the ticket said a worker thread; an analysis is a few milliseconds over a ring of copies, and the engine's thread is where the ring may be read without a lock):

* `analyze.thumbnails`: what is remembered (grid, count, oldest and newest frame, whether it is being made).
* `analyze.temporal {from?, to?, grid?, threshold?}`: for each cell of a grid (the thumbnail's own, or a coarser one) the largest change of brightness from one frame to the next and the frames where it **jumped**: a change over the threshold (default 0.05) that is also more than four times what that cell usually changes by (the median of its changes). A smooth move of the camera changes every cell a little all the time and reports nothing; a lamp that turns on reports its cell and its frame. A gap in the frames is not a change. The lists are cut (100 cells, 200 frames, 20 jumps a cell) and the answer says how many there were.
* `analyze.diff {a, b, grid?, limit?}`: two frames, region by region, the regions that changed most first.
* `assert.stable {from?, to?, region?, maxDelta}`: the mean brightness of a region of cells never changes by more than `maxDelta` from one frame to the next.
* `assert.image {golden, tolerance?, heatmap?, width?, height?}`: the scene as it looks now (a render, like `capture.frame`, at the golden's size) against a stored picture, with a `tolerance` of `channel` (how far one channel may be) and `pixels` (how many may differ). `assert.record {golden}` (controller) stores the picture as it is now. A golden is named, never a path: letters, digits, `-`, `_` and `.`, kept in the folder `goldens` of the working directory (`--inspect-goldens DIR`, or `InspectConfig::goldenDirectory`), and the engine reads and writes nothing outside it. The compare is the pure function `compareImages`, shared with the tests.
* `assert.measure {rect, stat?, channel?, space?, min?, max?}`: a number measured on the picture is within bounds.

A failed assertion is the error `assertion_failed` (code 1010, with the numbers in its data; for `assert.image` the `heatmap` is a PNG, base64, red where the pictures differ and a dark copy of the picture elsewhere, left out above 2 MB) and the event `assertion`. A call that is wrong (a name that is not a golden, no bound) is `bad_params`, not a failed assertion.

The first real use is the lights-popping bug (#16). The checks of the ticket are tests on a real GPU (`tests/integration/inspect/EngineThumbnails.test.cpp`): a lamp that turns on at frame 40 is found at frame 40 and the pool of light is centred on its cell; a camera that moves 4 cm a frame over lit ground reports nothing at the default threshold; a golden passes when the scene is only built again and fails with a heatmap when a lamp moved. The overhead is in `profiling.md`.

## Events and the log

Beside the records, the inspection server keeps **events** (`events.read {since?, max?}`): a ring with a cap of 256 KB and 2,000 events, every one with a number that is never used twice in the session (a client that reads with the last number it saw gets exactly what is new, also after a reconnect; `lost` says when what it missed was overwritten). The kinds: `state` (running, paused or stepping), `progress` (a long step), `hitch` (a frame much slower than the ones before, found by the profiler while `developer.profiler` is on), and `log` (the warnings and errors of the log, rate-limited, see `logging.md`). They are also pushed to every connected client as they happen. The trace events (`trace.subscribe`) are pushed and not kept: what they say is in the store (`trace.query`). `engine.log {level?, since?, max?}` reads the recent lines of the log from a ring of its own (a flood of lines does not push the events out). The answers carry `warnings`, the warnings and errors since that client's last answer (at most 20 at once; the rest come with the next). `assertion` (a failed `assert.*` call: `method`, `message`, `frame` and the details of the error). Not built yet: the kinds `edit` (#9) and `disconnect`, and an event every K frames.

## The work the core does, counted

The overhead of the inspection is judged by counting the work first (decision #162, the method of #167 (overhead method)): `trace.topics` gives each topic's `signals` (written since the start, dropped ones not counted) and `bytes` (a signal is 48 bytes); the metrics `telemetry.signals`, `telemetry.bytes` and `telemetry.ringUsed` (a percent) say what the last frame wrote and how full the store's ring is. The inspector's own work is in the profile as the scopes `Inspect: pump` and `Inspect: trace` (see `profiling.md`).

## What is not here yet

The `physics` and `assets` topics of the ticket are not built. The renderer's topics, and the thumbnail with the analysis of it, exist only in an engine that has a renderer (a window): a headless engine tells of its profiler and its statistics only, and the analysis methods answer `unsupported` with the reason.
