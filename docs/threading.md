# Threads

**Every call into Lens must come from the thread that created the engine.** That is `Engine`, `Scene`, `Assets`, `Input`, `Actions`, `Window`, `DebugDraw`, `Canvas`, `Physics`, `Audio`, the
entities' hooks (the engine calls them from the frame loop, on that thread) and the objects you get from them. Nothing in Lens is thread-safe, and nothing
runs a thread of its own that calls your code. (With a sound device, the audio library mixes on a thread of its own; it only reads numbers that the engine's thread sets, and never calls anything
of yours: see `audio.md`.)

The one exception is `Lens::lastError()`: the message is kept per thread, so a thread that makes a call reads the error of its own call.

Why: the scene, the assets and the graphics device share state without locks, and `Transform&` and similar references stay valid only until the scene
changes. Keeping to one thread keeps all of that simple. Multi-threading (loading assets in the background, physics, audio) is planned, and will come
with its own rules; it will not change what is promised here for code that stays on one thread.

## Checks

In **Debug builds** the entry points that change something check the calling thread (`internal/util/ThreadGuard.hpp`): creating, destroying, parenting and attaching
entities, loading and creating assets, the frame calls (`beginFrame`, `endFrame`, `run`), settings, and rendering to an image. A call from another thread
prints which call it was and ends the program, instead of corrupting the scene a frame later. Getters are not checked, and release builds check nothing.

Static registration (`LENS_ENTITY`, `LENS_GAME`) happens while the program starts, before `main`, and is guarded by a lock: it may run on any thread.
