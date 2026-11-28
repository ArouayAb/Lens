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

`Off < Armed < Watch < Deep`. The engine has one mode (`Telemetry::setMode`; the Zoom adapter sets it from `session.setInspectMode`). A topic runs at the engine's mode when its level is reached, and is Off otherwise, so level says the cost class: **Armed** a number that is free, **Watch** cheap and not growing with the scene, **Deep** costs what was asked for. A topic that is Off costs one branch (`on()`); a metric's value and a record's lambda are not evaluated.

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

## What is not here yet

The protocol methods and first record topics (#8) are not on the core yet. The topics the engine has (the profiler's scopes and the statistics) are all level Armed, so Zoom lists Watch and Deep only once a topic whose level is above Armed is registered (the first records, #8).
