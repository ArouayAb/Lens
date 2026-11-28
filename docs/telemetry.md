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

Names are letters, digits, `.`, `_`, `-` (at most 64); a duplicate, a bad name, no owner or the level Off throws with the reason.

## Modes

`Off < Armed < Watch < Deep`. The engine has one mode (`Telemetry::setMode`; the Zoom adapter sets it from `session.setInspectMode`). A topic runs at the engine's mode when its level is reached, and is Off otherwise, so level says the cost class: **Armed** a number that is free, **Watch** cheap and not growing with the scene, **Deep** costs what was asked for. A topic that is Off costs one branch (`on()`); a metric's value and a record's lambda are not evaluated.

* `pinTopic(name, mode)` fixes one topic by hand (until `unpinTopic`).
* `escalate(K)`: for K frames the topics made with `escalates` run at Deep (a hitch calls it), then go back.
* Every change takes effect at the next `beginFrame`, never in the middle of a frame.

## Store and sinks

The store is one ring of fixed-size signals (48 bytes), sized once from `TelemetryLimits::storeBytes`; nothing is allocated after start-up. The oldest frame is the one overwritten and a frame is kept whole or not at all. A record topic stores **changes** (entered, left, changed) and a full **snapshot** every `snapshotEveryFrames` frames, so replaying from the last snapshot gives the set. A frame with more signals than the ring holds, or a topic with more than 1024 subjects, drops the extra ones and counts them.

A **sink** (`Sink::frameEnded(frame)`) is given each finished frame on the engine's thread; the view is valid during the call, so copy what you keep. `addSink` starts at the next frame, `removeSink` is immediate (a sink may remove itself inside its call). At most 8 sinks.

## What is not here yet

The profiler (#175), the statistics (#176), the overlay (#177) and the protocol methods and first record topics (#8) are not on the core yet, and the engine registers no topic: Zoom lists Watch and Deep only once there is one.
