# 2. Core concepts

This chapter gives names to the ideas you met in the quick start. Everything later in the guide builds on it.

## The big picture

```
 your game (an executable you build)                              the Lens shared library
┌──────────────────────────────────────┐                ┌───────────────────────────────────────┐
│ Entity classes   (LENS_ENTITY)        │   registers    │ window · graphics (Vulkan) · input     │
│ one Game class   (LENS_GAME, optional)│ ─────────────► │ scene · assets · physics · audio       │
│ lens.json, scene files, assets        │                │ settings · frame loop · command line   │
│ generated main() → runApplication()   │ ◄───────────── │ calls your hooks every frame           │
└──────────────────────────────────────┘     hooks      └───────────────────────────────────────┘
```

Like Unity or Unreal, **the engine runs the program**. You do not write the loop. You write *behaviour* and the engine calls it:

| You want to... | You use |
|---|---|
| place objects, set up cameras and lights, using existing behaviours | a **scene file** (JSON), no C++ |
| write a new behaviour for a kind of object (a player, a coin, a door) | an **`Entity`** class |
| have logic that belongs to no object (the rules, the score, building the level, the keys of the game) | one **`Game`** class |
| say what the program is called, where it starts and what its default settings are | the **project file** `lens.json` |
| take full control (your own `main`, your own loop) | `Lens::Engine::create` and `engine->run()` (see [chapter 3](03-projects-and-building.md#writing-your-own-main)) |

## What happens when a game runs

`Lens::runApplication` (what the generated `main` calls) does this, in order:

1. Reads the **command line** (`--help`, `--headless`, `--frames`, ...). Options it does not know are offered to your `Game` (`onOption`).
2. Finds the **project file** `lens.json` and reads it.
3. Lets your `Game` adjust the engine configuration (`onConfigure`).
4. Creates the **engine**: the window, the graphics device, the scene, the assets. Loads the player's **settings file** on top of the game's default settings.
5. Loads the **startup scene** named in `lens.json`.
6. Calls `Game::onStart`.
7. Runs the **frame loop** until the window is closed (or `--frames` is reached). Each frame:
   1. window events and input are read, and the state of the actions is worked out;
   2. the clock advances;
   3. the **fixed steps** run (zero or more times): every entity's `onFixedUpdate`, then the physics simulation moves the rigid bodies;
   4. every entity gets `onStart` (the first time it is seen) and then `onUpdate`; entities marked with `destroy()` are removed once all of them have run;
   5. touch events are sent (`onTriggerEnter`, `onCollisionEnter`, ...);
   6. sounds are updated (`AudioSource` parts follow their entities);
   7. `Game::onUpdate`;
   8. the frame is drawn and shown (`endFrame`).
8. Calls `Game::onShutdown`, saves a screenshot if asked, destroys the engine and returns the exit code.

## The pieces

### Engine

The `Engine` (`lens/app/Engine.hpp`) is the root object. It owns everything else and gives you access to it:

```cpp
engine->scene()      // the entities of the world
engine->assets()     // meshes, textures, materials, models, sounds, fonts
engine->input()      // keyboard, mouse, gamepads (raw)
engine->actions()    // what the player can do, and which keys do it
engine->physics()    // ray casts, overlaps, moving a character, pushing rigid bodies
engine->audio()      // playing sounds
engine->canvas()     // text and rectangles on the screen
engine->debug()      // lines and shapes for the developer
engine->window()     // null in a headless engine
engine->settings(), applySettings(), saveSettings(), ...
engine->stats(), capabilities(), time(), deltaTime(), frameCount()
```

Inside an entity you have shortcuts for the ones it needs: `scene()`, `assets()`, `input()`, `actions()`, `physics()`. Inside a `Game`, you are handed the engine in `onStart`.

### Scene, entity and parts

A **scene** (`lens/scene/Scene.hpp`) holds all the **entities** of the world. An entity is just an id (`EntityId`), a name, and a collection of **parts**:

| Part | What it does |
|---|---|
| `Transform` | where it is, how it is turned and how big it is. **Every entity has one.** |
| `MeshRenderer` | draws a mesh with a material |
| `CameraSettings` | makes it a camera |
| `DirectionalLight`, `PointLight` | makes it a light (sun, lamp) |
| `Collider` | a shape things can touch |
| `RigidBody` | the physics engine simulates it |
| `AudioSource` | a sound that plays from where it is |

Parts are plain structs, read and written **by type**:

```cpp
scene.set(lamp, Lens::PointLight{{1, 0.2, 0.1}, 4.0f, 8.0f});   // give a part, or replace it
if (auto* light = scene.component<Lens::PointLight>(lamp)) light->intensity = 8;   // null if there is none
bool lit = scene.has<Lens::PointLight>(lamp);
scene.remove<Lens::PointLight>(lamp);
```

There is no way to add part types of your own. Behaviour and game state live in your `Entity` classes instead.

`EntityId` is safe to keep: it carries a version, so after the entity is destroyed `scene.exists(id)` is false, and the id is never taken for a newer entity that reused the slot.

### Entity (behaviour)

An `Entity` (`lens/scene/Entity.hpp`) is the C++ class that gives one entity its behaviour. A scene entity may have **at most one** such object (combine behaviours by
holding helper objects inside it). The scene owns it. Chapter 5 covers this in depth.

> The same word is used for two things: the **scene entity** (an id with parts) and your **`Entity` class** (its behaviour). A scene entity can exist without any
> `Entity` object (a floor, a light); an `Entity` object is always attached to a scene entity.

### Game

One optional class derived from `Lens::Game` for everything that belongs to no entity. Chapter 5 covers this too.

### Assets and handles

Meshes, textures, materials, models, environments (skies), fonts and sounds are **assets**. They live inside the engine (mostly on the GPU), and you refer to them
with small copyable **handles**: `MeshHandle`, `TextureHandle`, `MaterialHandle`, `ModelHandle`, `EnvironmentHandle`, `FontHandle`, `SoundHandle`.

* A handle carries a *generation*. If an asset is released and its slot reused, the old handle finds nothing; it is never mistaken for the new asset.
* **What you create or load, you `release`**, one call per reference. Loading the same file twice gives the same handle and counts two references.
* A failed call returns an invalid handle (`handle.valid()` is false), and `Lens::lastError()` says why.

Details in [chapter 7](07-assets-and-graphics.md).

## Rules of the public API

Because Lens is a shared library built with its own compiler and used with yours, its public API follows strict rules. They shape how you use it:

* **Interfaces, not classes.** `Engine`, `Scene`, `Assets`, `Input`, `Actions`, `Physics`, `Audio`, `Canvas`, `DebugDraw` and `Window` are abstract. You never construct or
  `delete` them. The library makes them; `Lens::Ptr<Engine>` (what `Engine::create` returns) releases the engine for you.
* **Memory is freed by the module that allocated it.** So your `Entity` and `Game` objects are allocated with `new` in *your* program and freed by *your* program
  (through their `release()` function). You never see this unless you override `release()`.
* **No exceptions cross the boundary.** A failing call returns `false`, `nullptr` or an invalid handle, and you ask `Lens::lastError()` for the reason.
  `Engine::create` is the one helper that throws a `Lens::Error` (it is inline, so the throw happens on your side).
* **Only plain types** cross the boundary: numbers, `const char*`, Lens' own math types, and handles. Convenience overloads that take `std::string` or return
  `std::vector` are inline in the headers and compile in your program.
* **No third-party types** appear in the public headers.

### Handling errors

```cpp
Lens::ModelHandle model = engine->assets().loadModel("tree.gltf");
if (!model.valid()) {
    std::fprintf(stderr, "could not load the tree: %s\n", Lens::lastError());   // for example: the file name and what is wrong with it
}
```

`lastError()` returns the message of the last failed call **on this thread**; it stays valid until the next call into Lens on the thread. Read it right after the failure.
Error messages name files and say what is wrong (`Scene file demo.json: unknown mesh 'dragon'`).

Files are not trusted: a damaged scene, model, image, sound or settings file gives an error, never a crash or a read outside the file.
(One exception: fonts and Ogg Vorbis sounds are read by libraries that defend only against *accidental* damage. Treat them as part of your game, not as input from strangers.)

## Time

| | |
|---|---|
| `time()` | seconds since the engine started (constant if you set `ClockConfig::fixed` or `--fixed-time`) |
| `deltaTime()` | seconds the last frame took |
| `fixedDeltaTime()` | seconds in one fixed step (1/60 by default), for `onFixedUpdate` |

Two habits that keep a game correct on any computer:

* **Move with `deltaTime()`**: `position += velocity * deltaTime()`, so speed does not depend on the frame rate.
* **Or compute the pose from `time()`** (a spinner, an orbit): the same time always gives the same picture, which is useful for screenshots and tests.

## Threads

**Every call into Lens must come from the thread that created the engine.** Nothing in Lens is thread-safe, and nothing calls your code from another thread.
Your entity hooks already run on that thread. The only exception is `Lens::lastError()`, whose message is kept per thread.

In debug builds, calls that change state check the thread and stop the program with a message that names the call, instead of corrupting the scene a frame later.
If you want background work (loading, pathfinding), do it in your own threads on *your* data and hand results to the engine thread to apply.

## Names and conventions

* Everything lives in the namespace `Lens`.
* Angles are always an `Angle`, never a bare float; scene files write angles in **degrees**.
* The world is **right-handed, Y up, and a camera looks down -Z**. See [Math and conventions](06-math.md).
* Colours of lights and materials are in **linear light**; colours you pick (hex codes) are **sRGB** and converted for you where it matters. See [chapter 7](07-assets-and-graphics.md#colours).
