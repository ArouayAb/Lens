# 5. Entities and the game

This is the chapter about writing **behaviour**: the C++ that makes your game do things. There are two kinds of class you write:

* an **`Entity`**: the behaviour of *one thing* (a player, a coin, a door, a spinning fan), many instances of which can exist;
* the **`Game`**: the one object for everything that belongs to *no thing* (the rules, the score, building the level, the keys of the game).

## Entities

Derive from `Lens::Entity`, override the hooks you need, and register the class with one line.

```cpp
#include <lens/lens.hpp>

// Slides the entity up while W is held.
class Climber final : public Lens::Entity {
public:
    explicit Climber(const Lens::Properties& properties)
        : speed_(static_cast<float>(properties.number("speed", 1.0))) {}

    void onUpdate() override
    {
        if (input().isDown(Lens::Key::W)) transform().position.y += speed_ * static_cast<float>(deltaTime());
    }

private:
    float speed_;
};
LENS_ENTITY(Climber);   // that is all: the engine now knows a type called "Climber"
```

A scene file can now say `{ "type": "Climber", "speed": 2 }`, and code can say `scene.spawnType("Climber", "Player")`. There is no registration
call and no list of classes: `LENS_ENTITY` makes a small global object that tells the library about the type while the program starts. (C++ has no reflection; this macro is
what Unreal's header tool or a classpath scan do for you elsewhere.) The name is the class name, as text. Nothing is looked up by name while the game runs: a frame only calls virtual functions.

**Constructors.** A type used from a scene file (or `spawnType` / `attach(entity, "Name")`, which make it by name) needs a default constructor `T()`, or one taking `const Lens::Properties&`
that reads its settings. A type you create from code with `scene.spawn<T>(name, args...)` or `scene.attach<T>(entity, args...)` gets **your arguments** passed to its constructor, whatever they are
(`scene.spawn<Coin>("Coin", 10)`). `Properties` is made by the engine: you cannot build one in code, so a class that *only* has the `Properties` constructor can be made by name
(with default settings) but not with `spawn<T>()`. A class that is made both ways has two constructors:

```cpp
class Climber final : public Lens::Entity {
public:
    Climber() = default;                                                              // from code: scene.spawn<Climber>("Player"), or by name with defaults
    explicit Climber(float speed) : speed_(speed) {}                                  // from code: scene.spawn<Climber>("Player", 2.0f)
    explicit Climber(const Lens::Properties& p) : speed_(static_cast<float>(p.number("speed", 1.0))) {}   // from a scene file
    // ...
private:
    float speed_{1.0f};
};
```

(When a type has both a default constructor and a `Properties` one, the engine uses the `Properties` one for scene files and `spawnType`.)

### The hooks

| Hook | When it is called |
|---|---|
| `onStart()` | once, on the first frame after the object was attached, before its first `onUpdate` |
| `onFixedUpdate()` | zero or more times a frame, at a **fixed interval** (see [Fixed update](#fixed-update-the-same-at-any-frame-rate)). Not before `onStart`. |
| `onUpdate()` | every frame |
| `onTriggerEnter/Stay/Exit(EntityId other)` | a trigger collider and another collider began, keep, or stopped overlapping (see [Physics](09-physics.md#events-what-touched-this-entity)) |
| `onCollisionEnter/Stay/Exit(EntityId other)` | the same for two solid colliders |
| `onDestroy()` | when the entity is removed (not when the whole engine shuts down) |

Override only what you need. All the hooks must **not let an exception out**.

### What an entity can use

All of this works from `onStart` on. **Not in the constructor**: at that moment the object is not part of the scene yet.

| | |
|---|---|
| `transform()` | this entity's position, rotation and scale. Write to them to move it. The reference is valid until entities are created or destroyed. |
| `id()`, `name()` | this entity |
| `scene()` | create, find and destroy entities; read and change their parts |
| `assets()` | meshes, materials, models, sounds, fonts |
| `input()` | the keyboard, the mouse and gamepads: `isDown`, `wasPressed`, `mouseDelta()`, ... |
| `actions()` | what the player can do (`wasPressed(jump)`, `value(moveX)`); see [chapter 8](08-input.md) |
| `physics()` | ray casts, overlap tests, moving a character, pushing bodies |
| `deltaTime()`, `time()`, `fixedDeltaTime()` | seconds since the last frame, since the start, and in one fixed step |
| `destroy()` | remove this entity, after every entity has run this frame |

An entity does **not** have direct access to the engine, so it cannot reach the canvas, audio or settings. Two ways to deal with that:
keep the work that needs the engine in your `Game` (which has it), or give the entity what it needs when you create it (`scene.spawn<Coin>("Coin", &engine)`).

### Properties: settings from a scene file

`Properties` has three functions, each with a fallback for when the key is missing:

```cpp
double      number(const char* name, double fallback) const;
Vec3        vec3(const char* name, const Vec3& fallback) const;
const char* text(const char* name, const char* fallback) const;     // the pointer is valid during the constructor: copy it into a std::string
```

Everything in an entity's scene entry that the engine does not read itself (`name`, `type`, `parent`, `transform`, `mesh`, `material`, `camera`, `light`, `pointLight`, `collider`, `rigidBody`)
becomes a property: a number, a string or `[x, y, z]`. An entry that has anything else (an object, a list of four numbers) is an error that names the key.

```json
{ "name": "Fan", "mesh": "cube", "type": "Rotor", "speed": 360, "axis": [0, 0, 1], "label": "ventilation" }
```

### Creating, finding and removing entities

```cpp
// A new entity with behaviour:
Coin& coin = scene().spawn<Coin>("Coin", /* constructor arguments */);   // the new entity's object; coin.transform().position = ...
// (T's constructor gets the arguments; a class with only a Properties constructor cannot be made this way: use spawnType)
Lens::EntityId e = scene().spawnType("Coin", "Coin 2");                  // by name, default settings; NullEntityId if the type is unknown

// Behaviour for an entity that exists:
scene().attach<Spin>(floorId);                                           // or: scene().create("Fan").attach<Spin>()
scene().attach(floorId, "Spin");                                         // by name

// Find the object again:
if (Coin* c = scene().get<Coin>(entityId)) c->collect();                 // null if the entity has no object or it is another type
Lens::EntityId boss = scene().find("Boss");                              // by name, NullEntityId if none

// Remove:
destroy();                                                               // this entity, after everybody has run this frame
scene().destroyLater(otherId);                                           // any entity, the same way
```

* **Always remove entities with `destroy()` / `destroyLater()` from inside hooks.** The entity disappears after every entity has run this frame, so nobody is deleted while it is
  still executing. `scene().destroy(id)` removes at once and is for code outside the entity hooks.
* An entity has **at most one object**. Combine behaviours by keeping the logic in helper classes that your entity owns. `Scene::attach<T>` on an entity that already has one fails
  (the new object is released at once and `lastError()` says why); use the `bool attach(EntityId, Entity*)` form if you want to check.
* The object is allocated in your program (`new`) and released by it, through `Entity::release()`, never by the library's allocator. You do not need to think about this unless you override `release()`.
* Entities created while the hooks run (a coin spawning a particle) get their `onStart` on the **next** frame, and do not run `onUpdate` in the frame that made them.

### Talking between entities

There is no message system; entities find each other through the scene.

```cpp
class Turret final : public Lens::Entity {
public:
    void onStart() override { target_ = scene().find("Player"); }
    void onUpdate() override
    {
        if (!scene().exists(target_)) return;                              // it may be gone: ids are safe to keep, pointers are not
        const Lens::Vec3 toTarget = scene().worldTransform(target_).position - scene().worldTransform(id()).position;
        transform().rotation = Lens::Quat::lookRotation(normalize(toTarget));   // -Z points at the target
    }
private:
    Lens::EntityId target_;
};
LENS_ENTITY(Turret);
```

Keep **ids** between frames, not `Entity*` or `Transform&`: an object is gone when its entity is destroyed, and a reference is only valid until entities are created or destroyed.
`scene().get<T>(id)` gives you the object when you need to call one of its functions (a `Player::addCoin()`).

### Fixed update: the same at any frame rate

`onUpdate` runs once per frame, so it runs more often on a fast computer. That is right for animation and input, and wrong for things like *"apply a force"* or
*"count down a physics timer"*. `onFixedUpdate` runs in steps of a **fixed length** (`fixedDeltaTime()`, 1/60 s by default, a setting: `physics.stepsPerSecond`).
Every frame the engine runs as many steps as the time that passed asks for: two at 30 fps, one at 60, usually none at 300. At most 8 steps run in a frame, so a game that cannot keep up
runs slower instead of spending more and more time catching up.

```cpp
void onFixedUpdate() override
{
    physics().addForce(id(), {0, 20, 0});   // a thrust: applied every step, so the same strength at any frame rate
}
```

Use `onUpdate` for input, animation and drawing UI; use `onFixedUpdate` for forces and anything that should be identical at every frame rate.

### Good habits

* **Move with `deltaTime()`** (`position += velocity * deltaTime()`) so speed does not depend on the frame rate.
* **Or compute the pose from `time()`**, as `Spin` and `Orbit` do: the same time always gives the same picture, which is handy for tests and screenshots.
* Keep state in your entity's members. There is no way to add your own parts to the scene.
* Define input **actions** once, in `Game::onStart` (or an entity's `onStart`), not in `onUpdate`.
* Keep entity classes small and single-purpose (`Spin`, `Health`, `Pickup`); put the glue in the `Game`.

### Types that come with the engine

| Type | Settings | Does |
|---|---|---|
| `Spin` | `axis` (vec3), `speed` (degrees a second) | turns the entity around an axis |
| `Orbit` | `center`, `radius`, `speed`, `phase`, `bob`, `spin` | circles a point, optionally bobbing and spinning |
| `FlyCamera` | `moveSpeed`, `lookSensitivity` | a free-flying camera: `W A S D`, `Q`/`E` down/up, `Shift` faster, hold the right mouse button to look |

## The game

Logic that belongs to no entity goes in one class derived from `Lens::Game`. A program has **at most one**, the engine makes it, and it is optional.

```cpp
#include <lens/lens.hpp>

class MyGame final : public Lens::Game {
public:
    void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override
    {
        engine_ = &engine;
        engine.scene().spawn<Player>("Player");
        jump_ = engine.actions().define("jump", Lens::ActionKind::Button, "Jump", {Lens::Key::Space, Lens::GamepadButton::A});
    }

    void onUpdate(double deltaTime) override
    {
        time_ += deltaTime;
        engine_->canvas().text({20, 20}, "Time " + std::to_string(static_cast<int>(time_)));
    }

private:
    Lens::Engine* engine_{nullptr};
    Lens::ActionHandle jump_;
    double time_{0};
};
LENS_GAME(MyGame);
```

The hooks run in this order, once each except `onUpdate`:

| Hook | When | Use it to |
|---|---|---|
| `onOption(arguments, count)` and `usage()` | the command line has an argument the engine does not know | add options such as `--seed 7` (see [chapter 3](03-projects-and-building.md#options-of-your-own)) |
| `onConfigure(EngineConfig&)` | before the engine is made | change the configuration: the settings file, developer tools, anything. Strings you put in it must outlive the engine (make them members). |
| `onStart(Engine&, const GameInfo&)` | the engine exists and the startup scene is loaded | build the world, define actions, load assets |
| `onUpdate(double deltaTime)` | every frame, **after every entity has run**, before drawing | check rules, draw the HUD |
| `onShutdown()` | the frame loop is over; the engine still exists | save progress, write a log. You do **not** need to release assets: the engine frees everything when it is destroyed. (A `--screenshot` is made *after* `onShutdown`, and a released asset is not drawn.) |

`GameInfo` has the window `title` and the `projectDirectory` (empty if there is no project file).

* A `Game` object is created with `new` in your module and freed through `release()`; its destructor runs while the engine still exists (so it may destroy its entities).
* The `Game` holds the `Engine&`; that is the one place you reach everything: canvas, audio, settings, window.
* Put the `LENS_GAME` line in a `.cpp` file that is part of the executable itself (as for `LENS_ENTITY`).

### What goes where?

| Question | Answer |
|---|---|
| Does the code describe one thing that exists in many copies? | An `Entity` |
| Does it need the canvas, audio, settings or window? | The `Game` (entities can be given what they need) |
| Is it the score, lives, win/lose, which level is loaded? | The `Game` (plain C++ classes it owns; Collector keeps its rules in a library that does not even include Lens) |
| Is it a placement (where a thing is, which material it has)? | The scene file |
| Is it a setting of one thing (a speed, a colour)? | A property in the scene file |

A pattern that works well and tests easily: keep the **rules** in plain C++ classes with no engine types (`Rules`: coins, lives, time left, "did we win"), keep the **entities** thin
(they tell the rules what happened: *"a coin was touched"*), and let the `Game` connect the two and draw the result.

## Putting it together: a pickup

A coin that spins, and is collected when the player touches it. The coin is a trigger; the player has a collider (see [chapter 9](09-physics.md)).

```cpp
// coin.cpp
#include <lens/lens.hpp>
#include <string>
#include "player.hpp"   // your own Player entity class, with an addCoins(int) function

class Coin final : public Lens::Entity {
public:
    explicit Coin(const Lens::Properties& properties) : worth_(static_cast<int>(properties.number("worth", 1))) {}

    void onUpdate() override
    {
        transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(120.0f * static_cast<float>(time())), Lens::Vec3::unitY());
    }

    void onTriggerEnter(Lens::EntityId other) override
    {
        if (scene().name(other) == std::string("Player")) {      // who touched us?
            if (auto* player = scene().get<Player>(other)) player->addCoins(worth_);
            destroy();                                           // gone after every entity has run this frame
        }
    }

private:
    int worth_;
};
LENS_ENTITY(Coin);
```

```json
{ "name": "Coin", "mesh": "cube", "transform": { "position": [3, 0.5, 0], "scale": 0.3 }, "collider": { "shape": "sphere", "size": 0.5, "trigger": true }, "type": "Coin", "worth": 5 }
```

`std::string(scene().name(other))` is used because `name()` returns a plain `const char*` (no `std::string` crosses the library boundary). Chapter 14 builds a whole game like this.

## Common mistakes

| Symptom | Cause |
|---|---|
| `Unknown entity type` for a class that exists | The `LENS_ENTITY` file is in a static library; or the name in the scene file differs from the class name |
| Crash or garbage when calling `transform()` in a constructor | Services only work from `onStart` on |
| A reference to `transform()` is suddenly wrong | It was kept across a frame, or across creating/destroying entities: re-ask each time |
| A crash when destroying an entity from inside `onUpdate` | Use `destroy()` / `destroyLater()`, not `scene().destroy()` |
| Actions never fire | They must be defined (`actions.define`) before they are asked; define them in `onStart` |
| `setting 'x' must be a number, a string or [x, y, z]` | An entity entry has a key that is an object or a list of another length: only numbers, strings and 3-number arrays are properties |
