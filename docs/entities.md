# Making things move: entities, scenes and the game

Lens runs your game for you: **you do not write `main`**. You write the parts that are yours, and the engine finds them, creates them and calls
them every frame (like Unity and Unreal do).

| You want to... | Use |
|---|---|
| place objects and give them an existing behaviour | a **scene file** (JSON), no C++ |
| write a new behaviour for objects | an **Entity** (a C++ class) |
| have logic that belongs to no object: the rules, the score, the level, the keys of the game | a **Game** (one C++ class) |
| say what the program is called, where it starts, and what its settings are | the **project file** `lens.json`, no C++ |

The engine does the rest: it reads the command line, finds `lens.json`, creates the window and the graphics, loads the player's settings, loads the
start scene, runs the frame loop and quits. Run any Lens program with `--help` to see the options it understands.

## Reading and changing entities from a tool

The inspection server (`zoom/README.md`) tells an entity as one of these entries: `world.get` writes it (`internal/engine/scene/EntityJson.cpp`), and `world.spawn` and `world.set` read it through the loader's own readers, so there is one description of what a part looks like. A behaviour is written by its `type` only (its settings are not kept by the engine in a form it can write), and a mesh, material or sound made in code with no name is told in `unnamed` and left out.

## Parts, from code

What a scene file calls "mesh", "camera", "light", "pointLight" and "spotLight" are the parts an entity can have; every entity also has a `Transform`. From code they are
read and written **by type**:

```cpp
scene.set(lamp, Lens::PointLight{{1, 0.2, 0.1}, 4.0f, 8.0f});         // gives the entity the part, or replaces it
if (auto* light = scene.component<Lens::PointLight>(lamp)) light->intensity = 8;   // null if the entity has none; the pointer is the part itself
bool lit = scene.has<Lens::PointLight>(lamp);
scene.remove<Lens::PointLight>(lamp);                                   // not for Transform: every entity has one
```

`setMesh`, `setCamera`, `setLight`, `setPointLight` (and the matching `has...` and getters) are the same thing under shorter names. The kinds are
listed in `ComponentKind` (`lens/scene/Components.hpp`): a new kind of part, such as a collider, is one more value there, not new functions on `Scene`. There is no
way to add parts of your own: keep your game's state in your `Entity` classes.

## Hierarchy

An entity can have a **parent**. Its `Transform` is then measured from the parent, not from the world: where it is, how it is turned and how big it is *relative
to the parent*, so it follows when the parent moves, turns or grows. Without a parent a `Transform` is relative to the world, as before. A wheel is a child of its
car: you move the car, and the wheel's own numbers ("one unit to the right") stay the same.

```cpp
const EntityId car   = scene.create("Car");
const EntityId wheel = scene.create("Wheel").setParent(car, /*keepWorld=*/false);   // the wheel's Transform is now relative to the car
scene.transform(wheel).position = {1, 0, 0};                                       // one unit along the car's own x axis
scene.transform(car).position   = {10, 0, 0};                                      // the wheel is at x = 11 in the world

Lens::Mat4 where = scene.worldMatrix(wheel);          // exact, always; this is what is drawn
Lens::Transform t = scene.worldTransform(wheel);      // the same as position, rotation and scale (exact unless the parents' scales shear it)
```

* `setParent(child, parent, keepWorld = true)`: with `keepWorld` the child's `Transform` is rewritten so that it stays where it is in the world (it does not jump
  when you hang it under something); with `false` the numbers are kept and it jumps to what they mean under the new parent. A null parent makes it a root again.
  It returns false, and `lastError()` says why, for an entity that does not exist and for a loop (an entity under its own child).
* `parent(e)`, `childCount(e)`, `children(e)` (in the order they were added), `worldMatrix(e)`, `worldTransform(e)`.
* **Destroying an entity destroys everything below it**, children first, each with its own `onDestroy` (this goes for `destroyLater` too).
* The world matrix is worked out when it is asked for (the renderer asks for each drawn entity every frame): the parents' matrices, multiplied down the chain. An entity
  with a mesh, a point light or a camera is drawn, lit and seen from its **world** place. The direction of a directional light stays as written, in the world.
* **Models** are placed as a hierarchy too: `instantiate` makes a root entity (named after the file, or by the `name` you pass) with the `Transform` you give, and under
  it an entity for every node of the file, in the file's own hierarchy, each with its own placement. A node with several meshes has one more entity per mesh. Moving,
  turning or scaling the root moves the whole model; destroying it removes all of it. `Assets::modelEntityCount(model)` says how many entities that is.

## Scene files

A scene file lists entities. An entity has a name and any of these parts:

```json
{
  "ambient": [0.25, 0.25, 0.3],
  "materials": [ { "name": "wood", "image": "textures/wood.png", "filter": "linear", "wrap": "repeat" } ],
  "models":    [ { "file": "models/tree.gltf", "name": "Tree", "transform": { "position": [0, -1.25, -1] } } ],
  "entities": [
    {
      "name": "Crate",
      "mesh": "cube",
      "material": "wood",
      "transform": { "position": [0, 1, 0], "rotation": [0, 45, 0], "scale": 2 },
      "type": "Spin", "axis": [0, 1, 0], "speed": 90
    },
    { "name": "Eye",  "transform": { "position": [0, 1.5, 4] }, "camera": { "fov": 50 } },
    { "name": "Sun",  "light": { "direction": [-0.5, -1, -0.3], "color": [1, 0.95, 0.9], "intensity": 0.75 } },
    { "name": "Lamp", "transform": { "position": [2, 1, 0] }, "pointLight": { "color": [1, 0.2, 0.1], "intensity": 4, "radius": 8 } }
  ]
}
```

* `"parent": "Name"` hangs an entity under the entity of that name, and its `"transform"` is then relative to it. The parent must come before the entity in the file
  (models are read first, then the entities in order), so an entity can hang under a model's root (`"name"` on the model entry, the file's name by default) or under one of
  its nodes by their names; a model cannot hang under an entity.
* `rotation` is three angles in **degrees** (X, Y, Z). `scale` can be one number for all three axes.
* Meshes you can name: `cube`. Materials: `white`, `checker`, and your own from `"materials"`.
* A material can say how its texture is sampled, all optional: `"mipmaps": true` (smaller copies that stop distant textures
  from shimmering), `"filter": "nearest"` or `"linear"` (nearest keeps hard pixels, for pixel art), `"wrap": "repeat"`, `"clamp"` or
  `"mirror"` (or `["repeat", "clamp"]` for horizontal and vertical), `"anisotropy": 16` (sharpness at grazing angles, 1 turns it
  off).
* **Physically based materials.** A material is described the way glTF does it. Every key is optional: `"image"` (the colour picture, sRGB),
  `"baseColor": [r, g, b]` or `[r, g, b, alpha]` (a factor, multiplied with the picture), `"metallic"` and `"roughness"` (0 to 1),
  `"metallicRoughness"` (a picture: green is roughness, blue is metallic), `"normal"` (a normal map) with `"normalScale"`, `"occlusion"`
  (a picture, red channel) with `"occlusionStrength"`, `"emissive": [r, g, b]` (light the surface gives off by itself, linear values like
  lights) with `"emissiveImage"`, `"alphaMode"`: `"opaque"`, `"mask"` (cut out below `"alphaCutoff"`, 0.5 by default) or `"blend"`
  (transparent: drawn after the opaque objects, far to near), and `"doubleSided": true` (draw the back of the triangles too). Pictures other
  than `"image"` and `"emissiveImage"` are read as data, not as colours. Without `"image"` the surface is just its `baseColor`.
* **Lights.** `"light"` is the sun: it shines in one direction everywhere (`direction`), with a `color` and an `intensity`. `"pointLight"` shines in
  all directions from the entity's position, fades to nothing at `radius`, and has a `color` and an `intensity`. `"ambient"` at the top is the light
  that reaches everything. Colours are `[red, green, blue]` in linear light (1 is full brightness; more is allowed), not sRGB. What is left out keeps
  its default. At most 128 point lights are drawn at a time (the ones that matter most to the picture: brightness times reach over distance to the camera, so a big lamp a little farther beats a dim candle at the door). The defaults (sun 0.75, ambient 0.25) give a surface
  facing the sun full brightness.
* **Physics.** `"collider": { "shape": "box" | "sphere" | "capsule", "size": 0.5 or [x, y, z], "offset": [x, y, z], "trigger": false, "layer": 1, "mask": 4294967295 }` gives an entity a shape things can touch,
  and `"rigidBody": { "type": "static" | "dynamic" | "kinematic", "mass": 1, "friction": 0.5, "restitution": 0, "linearDamping": 0.05, "angularDamping": 0.05, "gravityScale": 1, "lockRotation": false,
  "continuous": false }` makes the engine simulate it (it needs the collider for its shape). Every key is optional. See `physics.md`.
* **Environment (the sky, opt-in).** `"environment": { "sky": { "zenith": [r, g, b], "horizon": [...], "ground": [...], "sunDirection": [x, y, z], "sunGlow": [...], "sunGlowStrength": 0,
  "intensity": 1 } }` (every key optional) or `"environment": { "file": "sky.hdr", "intensity": 1 }` (an equirectangular Radiance picture next to the scene file). It lights the scene from all
  around, shiny things reflect it and it is the background. Without the key a scene has none.
* Paths are relative to the scene file. Comments (`//`) are allowed.
* **`"type"`** gives the entity the behaviour of an Entity class, by name (see below). Every other key that the engine does not read itself (`name`, `transform`, `mesh`,
  `material`, `camera`, `light`, `pointLight` are the engine's) goes to the object as a setting: a number, a text or `[x, y, z]`.
* Mistakes give an error with the file name and the problem, for example
  `Scene file demo.json: unknown mesh 'dragon'`.

Load one with `./build/lens_demo my_scene.json`, or render it without a window:
`./build/lens_offscreen --scene my_scene.json --time 2 --output out.png`.
`./build/lens_inspect my_scene.json` lists what it contains, and needs no GPU.

## Entities

An **Entity** is the behaviour of one thing in your game. Derive from `Lens::Entity`, override the hooks you need, and register the class with one line.

```cpp
#include <lens/lens.hpp>

// Makes the entity slide up when W is held. Vec3, Angle, Quat... are Lens' own math types, see docs/conventions.md.
class Climber final : public Lens::Entity {
public:
    explicit Climber(const Lens::Properties& properties) : speed_(static_cast<float>(properties.number("speed", 1.0))) {}

    void onUpdate() override {
        if (input().isDown(Lens::Key::W)) transform().position.y += speed_ * static_cast<float>(deltaTime());
    }

private:
    float speed_;
};
LENS_ENTITY(Climber);   // that is all: the engine now knows a type called "Climber"
```

A scene file can now say `{ "type": "Climber", "speed": 2 }`, and code can say `scene.spawnType("Climber", "Player")` (default settings). `scene.spawn<T>(name, args...)` passes `args` to T's constructor; `Properties` cannot be built in code, so a class with only the `Properties` constructor cannot be made that way.
Nothing else: no registration call, no list of classes. `LENS_ENTITY` makes a small global object that tells the library about the type while the program
starts (the cost is one map insert, once; nothing is looked up by name while the game runs, a frame only calls virtual functions). C++ has no reflection,
so this macro is what Unreal's generator or Spring's classpath scan do for you elsewhere.

The hooks:

| Hook | When |
|---|---|
| `onStart()` | once, on the first frame after the object was attached, before its first `onUpdate` |
| `onUpdate()` | every frame |
| `onDestroy()` | when the entity is removed (not when the whole engine goes away) |

What an entity can use (all of it works from `onStart` on, not in the constructor: the object is not in the scene yet):

| | |
|---|---|
| `transform()` | this entity's position, rotation and scale; write to them to move it |
| `deltaTime()`, `time()` | seconds since the last frame, and since the start |
| `input()` | keyboard and mouse: `isDown`, `wasPressed`, `mouseDelta()` ... |
| `scene()` | create entities, find them by name, read or change their components |
| `assets()` | meshes, materials and models |
| `id()`, `name()` | this entity |
| `destroy()` | remove this entity after every entity has run this frame |

The constructor is `T()` or `T(const Lens::Properties&)`; the second reads the settings that the scene file gave (`number`, `vec3`, `text`, each with a default).
An entity has at most one object. Combine behaviours by keeping the logic in helper classes that your entity owns.

Good habits:

* **Move with `deltaTime()`** (`position += velocity * deltaTime()`), so speed does not depend on the frame rate.
* Or compute the pose from `time()` (as `Spin` and `Orbit` do): the same time always gives the same picture, which is handy for tests and screenshots.
* **Remove entities with `destroy()`** (or `scene().destroyLater(id)`). The entity disappears after every entity has run this frame, so nobody is deleted while still executing.

Entity types that come with the engine: `Spin` (axis, speed), `Orbit` (center, radius, speed, phase, bob, spin), `FlyCamera` (moveSpeed, lookSensitivity; W A S D, Q/E, Shift,
hold the right mouse button to look).

From code, without a name: `scene.spawn<Climber>("Player", ...)` makes an entity with its object, `scene.attach<Climber>(entity, ...)` or
`scene.create("Player").attach<Climber>(...)` gives an existing entity its behaviour, `scene.get<Climber>(entity)` finds the object again.
The object is allocated in your program and released by it (through `Entity::release()`), never by the library's allocator.

## The game

Logic that belongs to no entity goes in one class derived from `Lens::Game`: the rules, the score, the level that is built at the start, the keys of the game itself.

```cpp
class MyGame final : public Lens::Game {
public:
    void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override { engine_ = &engine; engine.scene().spawn<Player>("Player"); }
    void onUpdate(double deltaTime) override { /* check the rules */ }
private:
    Lens::Engine* engine_{nullptr};
};
LENS_GAME(MyGame);
```

The engine makes it and calls, in this order: `onOption` (for command line options the engine does not know; `usage()` describes them for `--help`),
`onConfigure` (to adjust the engine's configuration before it is made), then the engine is created and the start scene loaded, `onStart`, `onUpdate` every frame (after every
entity has run), `onShutdown`, and the object is released. A game does not need one. Hooks must not let an exception out.

## The project file and the program

`lens.json` is the one place that says what the program is. Every key is optional, and a key that does not exist is an error (so a typo is not ignored):

```json
{
  "title": "My game",
  "startupScene": "scenes/start.json",
  "settingsFile": "my_game.json",
  "window": { "resizable": true },
  "device": { "backend": "auto", "validation": true },
  "settings": { "graphics": { "msaa": 4 }, "developer": { "enabled": false } }
}
```

`settings` has the format of a settings file (`docs/testing.md` shows one): it is the game's default; the player's own settings file (in the user's settings folder, named after the
title unless `settingsFile` says otherwise) goes on top, and the command line goes on top of that. `startupScene` is relative to the project file. The project file is the one given with
`--project`, otherwise `lens.json` next to the program, in the current folder, or (for a development build) the one `lens_add_game` built in.

CMake does the rest:

```cmake
find_package(Lens REQUIRED)
lens_add_game(mygame SOURCES player.cpp mygame.cpp PROJECT lens.json)   # no main() anywhere
```

The files with `LENS_ENTITY` and `LENS_GAME` must be sources of the program itself (or an OBJECT library). If they were in a static library, the linker would drop their object
files because nothing refers to them, and the registration with them. (`lens_add_game(... LIBRARIES mylib)` is fine for code that the sources use directly, as Collector does with its logic.)

Prefer your own `main`? That works too: `Lens::Engine::create(config)` and `engine->run()` are the same engine, and `Lens::runApplication(argc, argv)` is what the generated `main` calls.

### The options of every Lens program

`--project FILE`, `--headless` (no window; the game runs without input), `--backend auto|vulkan|null`, `--frames N`, `--settings FILE`, `--msaa N`, `--devtools`,
`--screenshot FILE` (saved when the program is done), `--profile-out DIR` with `--profile-frames N` and `--profile-warmup N` (record the run with the profiler and save it), `--fixed-time S` (the same picture on every run), `--inspect PATH` with `--inspect-wait` (listen for the inspection tool on a Unix socket, and hold the engine at frame 0 until the tool lets it run; not in release builds), `--help`. The program's own options (the Game's `onOption`) are listed after them.

## Where things live

```
include/lens/scene/Entity.hpp     Entity, Properties, LENS_ENTITY, registerEntityType
include/lens/app/Game.hpp         Game, GameInfo, LENS_GAME, registerGameType
include/lens/app/Application.hpp  runApplication: what the generated main() calls
include/lens/scene/Scene.hpp      the scene interface (Scene::loadFile reads scene files; spawn, attach, get)
cmake/LensGame.cmake              lens_add_game
internal/engine/scene/EntitySystem.*    private: the registry of entity types, the built-in types, the per-frame update
internal/engine/app/Application.*     private: the whole life of a game (options, project, engine, loop)
internal/engine/app/CommandLine.*     private: the options of the engine
internal/engine/app/ProjectConfig.*   private: lens.json
internal/engine/scene/SceneLoader.*    private: the scene file loader
```
