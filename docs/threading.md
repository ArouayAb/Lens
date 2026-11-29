# Threads

**Every call into Lens must come from the thread that created the engine.** That is `Engine`, `Scene`, `Assets`, `Input`, `Actions`, `Window`, `DebugDraw`, `Canvas`, `Physics`, `Audio`, the
entities' hooks (the engine calls them from the frame loop, on that thread) and the objects you get from them. Nothing in Lens is thread-safe, and nothing
runs a thread of its own that calls your code (the engine's worker threads, below, run only its own work). (With a sound device, the audio library mixes on a thread of its own; it only reads numbers that the engine's thread sets, and never calls anything
of yours: see `audio.md`.)

The one exception is `Lens::lastError()`: the message is kept per thread, so a thread that makes a call reads the error of its own call.

Why: the scene, the assets and the graphics device share state without locks, and `Transform&` and similar references stay valid only until the scene
changes. Keeping to one thread keeps all of that simple. The engine does use more threads inside a frame (below), and loads files in the background; neither changes what is promised here for code that stays on one thread.

## What the engine does with more threads

`settings().performance.threads` (0 for the engine's choice, 1 for none) says how many threads work on a frame. The extra ones are **workers owned by the engine**. The rules they keep:

* **A worker never runs your code.** No entity hook (`onUpdate`, `onFixedUpdate`, the touch events), no `Game` hook, no callback of yours runs on a worker. Everything of yours is called from the thread that made the engine, in the
  same order as ever.
* **A worker only works inside a call that waits for it.** Today that is the physics step (`engine->beginFrame` runs the fixed steps): the thread that steps hands the simulation's jobs to the workers, helps with them,
  and goes on only when all of them are done. No work of the engine is left running behind your back between two calls, so `Transform&` and the other references stay valid exactly as before.
* **The results do not depend on the number of threads.** The same scene gives the same bodies, bit for bit, with 1 thread and with 14 (there is a test). A recorded run or a test can be made with `threads = 1` to have
  everything in one place, and the numbers are the same.
* **Workers touch no part of the scene.** The simulation keeps its own copy of what it needs (the bodies are Jolt's); the engine's thread copies the places in before the step and out after it.

What the workers are today:
* **The physics simulation**, inside the step (above).
* **Reading and decoding files for the loads that run in the background** (`Assets::loadModelAsync` and its kind): the file is read and decoded (a picture, a glTF with its pictures and meshes, an
  environment) into data that the job owns; a worker touches **no part of the assets, the scene or the graphics device**. It hands the result over through a flag with release and acquire
  ordering, and the engine's thread makes the assets from it (the upload to the GPU) inside its frame, a few milliseconds of it at most, in the order of the requests. With `performance.threads = 1` there is
  no worker: the engine's thread does the decoding too, a job a frame, with the same results. A job that is still running when the engine is destroyed is waited for. Your code never runs on these workers either.

* **The inspection server** (`--inspect PATH`, built with `LENS_INSPECT`, which the release preset leaves out): one thread reads and writes a Unix socket and does nothing else. It cuts messages out of the bytes, answers
  at once what needs no engine (`hello`, `describe`, `cancel`, and every refusal) and **queues the rest; it touches no part of the engine**. The queued requests run **on the engine's thread, at the start of `beginFrame`**
  (the inspection point), one at a time, so a request never sees a half-built frame (when nothing is waiting, the pump is two atomic reads: no lock and no allocation, which is what the Armed mode promises, and a test counts it), and no handler of the server runs on a thread of its own. While the engine is held (`session.pause`, or `--inspect-wait`) it
  stays inside `beginFrame`, running requests and polling the window's events; a `session.step` runs its frames and the answer comes when the last one is done, with nothing else run in between. A client that goes away
  never stops the engine. The picture methods (`capture.frame`, `measure.*`) draw on the engine's thread too, at that same point, with the engine's own `renderToImage` (an offscreen target on the same device): they only read, and a capture in the middle of a run leaves the state and the later pictures unchanged (there is a test). **The world methods** (`world.set`, `world.spawn`, `world.destroy`, `scene.load`, `camera.*`) change the scene on the engine's thread at the same point, between two frames: a request and the game's own code never run at the same time, so one cannot half-write what the other reads (a test makes the game write one member of an entity each frame while a client writes another). **The frame thumbnails** (`telemetry.md`) are written to their ring by the renderer on the engine's thread, and read by the analysis methods on the same thread at the inspection point, from a copy: no lock, and the GPU is never waited for (a thumbnail is read when its frame slot comes round again).

* **The log's tap** (`logging.md`): a log line is written by whatever thread has something to say (a worker that decodes a file, the engine's thread), and with the inspector on, the tap gives each warning and error to the event log, which is safe to write to from any thread (a mutex around its rings). The engine's thread pushes the new events to the connected clients at the inspection point; nothing of the engine is touched by the tap.
* **Telemetry** (`telemetry.md`): no thread of its own. The trace methods (`trace.query` and the others) run on the engine's thread at the inspection point like every method, and read finished frames only. Signals are emitted, the store is written and the sinks are called on the engine's thread, between `beginFrame` and `endFrame`; the server only changes the mode, through the request pump, at the inspection point.

More will come (culling, recording the drawing), under the same rules, and be listed here.

## Checks

The `tsan` preset builds everything with ThreadSanitizer and runs the tests (`cmake --workflow --preset tsan`): a thread that reads what another writes, without ordering, fails the test.

In **Debug builds** the entry points that change something check the calling thread (`internal/util/threading/ThreadGuard.hpp`): creating, destroying, parenting and attaching
entities, loading and creating assets, the frame calls (`beginFrame`, `endFrame`, `run`), settings, and rendering to an image. A call from another thread
prints which call it was and ends the program, instead of corrupting the scene a frame later. Getters are not checked, and release builds check nothing.

Static registration (`LENS_ENTITY`, `LENS_GAME`) happens while the program starts, before `main`, and is guarded by a lock: it may run on any thread.
