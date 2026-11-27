# 14. Tutorial: Coin Dash

In this tutorial you build **Coin Dash**, a complete small game: steer a ball around an arena and collect eight coins before 30 seconds run out. It uses almost everything from the
previous chapters: a project file, a scene file, entities, a game class, input actions, physics, sound, and the on-screen canvas. It is about 270 lines of C++, a good part of them comments.

![Coin Dash](images/coin-dash.png)

The finished game is in [`examples/coin-dash/`](examples/coin-dash/). Everything below was built and run against an installed Lens, and the code in this chapter *is* those files.
You can follow along by typing it in, or read it with the finished folder open.

**What you will use:** [projects](03-projects-and-building.md), [scenes](04-scenes.md), [entities and the game](05-entities-and-game.md), [input actions](08-input.md),
[physics](09-physics.md), [audio](10-audio.md), [the canvas](11-canvas.md).

## Plan

| Step | What | Lens features |
|---|---|---|
| 1 | The arena | project file, scene file, materials, camera, light, colliders |
| 2 | The player | `Entity`, actions, `physics().move` |
| 3 | The coins | a trigger collider, `onTriggerEnter`, `destroy()` |
| 4 | The rules and the screen | `Game`, spawning from code, the canvas, own command-line option |
| 5 | Sound | a sound made from numbers, `audio().play` |
| 6 | Run it, and make it yours | options, rebinding, ideas |

Set up Lens as in the [quick start](01-quick-start.md) (installed to a folder, for example `~/lens-install`). Make a folder `coindash/` for the files.

## Step 1: the arena

The arena never changes, so it is **data**: a scene file. The project file says which scene to start with.

**`lens.json`**

```json
{
  "title": "Coin Dash",
  "startupScene": "level.json"
}
```

**`level.json`**

```json
{
  // The parts of the level that never change: light, camera, floor and walls.
  // The player and the coins are made by the game (game.cpp), so that each round can be different.
  "ambient": [0.3, 0.3, 0.35],
  "materials": [
    { "name": "floor", "baseColor": [0.05, 0.07, 0.1], "roughness": 0.9 },
    { "name": "wall",  "baseColor": [0.3, 0.3, 0.35], "roughness": 0.6 }
  ],
  "entities": [
    { "name": "Camera", "transform": { "position": [0, 13, 9], "rotation": [-55, 0, 0] }, "camera": { "fov": 50 } },
    { "name": "Sun",    "light": { "direction": [-0.4, -1, -0.3], "intensity": 0.9 } },

    { "name": "Floor", "mesh": "cube", "material": "floor", "transform": { "position": [0, -0.1, 0], "scale": [20, 0.2, 20] }, "collider": {} },

    { "name": "Wall North", "mesh": "cube", "material": "wall", "transform": { "position": [0, 0.5, -10], "scale": [20.4, 1, 0.4] }, "collider": {} },
    { "name": "Wall South", "mesh": "cube", "material": "wall", "transform": { "position": [0, 0.5,  10], "scale": [20.4, 1, 0.4] }, "collider": {} },
    { "name": "Wall West",  "mesh": "cube", "material": "wall", "transform": { "position": [-10, 0.5, 0], "scale": [0.4, 1, 20.4] }, "collider": {} },
    { "name": "Wall East",  "mesh": "cube", "material": "wall", "transform": { "position": [ 10, 0.5, 0], "scale": [0.4, 1, 20.4] }, "collider": {} }
  ]
}
```

Look at what is there:

* Two **materials** by name (`floor` and `wall`), described the glTF way: a `baseColor` (linear light) and a `roughness`. Entities refer to them by name.
* A **camera** above and behind the arena, tilted 55° down (a negative rotation about X looks down). A camera in a scene file becomes the active camera by itself.
* A **sun**, a directional light. The default ambient light fills in the shadows.
* A **floor** and four **walls**, all made from the engine's built-in `cube` mesh, stretched with `scale`. The cube is 1 x 1 x 1, so `[20, 0.2, 20]` is a flat slab 20 wide, with its top at y = 0.
* `"collider": {}` gives each of them the default collider: a box the size of the unit cube, which follows the entity's scale. So the floor has a 20 x 0.2 x 20 box, and the walls are solid.

**`CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.25)
project(coindash CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Lens REQUIRED)

# No main(): the engine runs the program. The files with LENS_ENTITY and LENS_GAME are sources of the executable itself.
lens_add_game(coindash
    SOURCES coin.cpp player.cpp game.cpp
    PROJECT lens.json)
```

`lens_add_game` builds an executable with no `main` of your own. It lists three source files; create them now. For this step, put just a line in each so the project builds:

```cpp
// coin.cpp, player.cpp, game.cpp (for now)
#include <lens/lens.hpp>
```

Build and run:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=~/lens-install
cmake --build build
./build/coindash
```

You see an empty arena from above: a dark floor with a wall around it. (If the program says `Library not loaded: @rpath/libvulkan.1.dylib`, see the note in the
[quick start](01-quick-start.md#what-you-need).)

## Step 2: the player

The player is a ball that you steer. We make it an **entity** so it has behaviour, and we keep its code in a header so that other files (the coin) can talk to it.

**`player.hpp`**

```cpp
#pragma once
#include <lens/lens.hpp>

// The thing the player steers. It keeps count of the coins it has touched.
class Player final : public Lens::Entity {
public:
    Player(Lens::ActionHandle moveX, Lens::ActionHandle moveY, float speed) : moveX_(moveX), moveY_(moveY), speed_(speed) {}

    void onUpdate() override;

    void addCoin() { ++coins_; }
    [[nodiscard]] int coins() const { return coins_; }

private:
    Lens::ActionHandle moveX_;
    Lens::ActionHandle moveY_;
    float speed_;
    int coins_{0};
};
```

**`player.cpp`**

```cpp
#include "player.hpp"

void Player::onUpdate()
{
    // Two axes as one direction, never longer than 1, so going diagonally is not faster.
    const Lens::Vec2 direction = actions().vector(moveX_, moveY_);
    const float step = speed_ * static_cast<float>(deltaTime());   // a distance, not a speed: physics().move wants how far to go

    // Slides along the walls instead of stopping dead. The entity has a sphere collider, which move() needs.
    physics().move(id(), {direction.x * step, 0.0f, direction.y * step}, nullptr);
}

// No LENS_ENTITY here: the Game makes the Player from code, with its actions. (Only types made from a scene file need a name.)
```

What happens here:

* **Actions, not keys.** The player asks `actions().vector(moveX_, moveY_)` for a direction. It does not know which keys these are: the game defines the actions with their default keys (step 4),
  and the player may change them. `vector` combines the two axes into one direction that is never longer than 1, so moving diagonally is not faster.
* **A distance, not a speed.** `physics().move` takes how far to go *this frame*, so we multiply by `deltaTime()`.
* **`move` slides along walls.** The ball needs a collider that is a sphere or a capsule for that; we add it when we create the ball (step 4). Walking into a wall, it slides along the wall; in a corner it stops.
* The constructor takes the action handles and the speed. A scene file could not make this class (it only knows constructors without arguments, or with `Properties`), so there is no `LENS_ENTITY`: the
  game creates it from code.
* `addCoin()` and `coins()` are how the coins tell the player, and the game asks the player, about the score.

## Step 3: the coins

A coin turns, and when the player touches it, the coin disappears and the player gets a point.

**`coin.cpp`**

```cpp
#include <lens/lens.hpp>

#include "player.hpp"

// A coin turns, and is collected when the player touches it. It is a trigger (see level building in game.cpp), so nothing is blocked:
// the engine only tells both entities that they began to overlap.
class Coin final : public Lens::Entity {
public:
    void onUpdate() override
    {
        const float angle = 120.0f * static_cast<float>(time());   // degrees a second, from the clock: the same time gives the same picture
        transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(angle), Lens::Vec3::unitY());
    }

    void onTriggerEnter(Lens::EntityId other) override
    {
        if (Player* player = scene().get<Player>(other)) {   // null if `other` is not a Player (a wall, say)
            player->addCoin();
            destroy();                                       // removed once every entity has run this frame
        }
    }
};
LENS_ENTITY(Coin);   // also usable from a scene file: { "type": "Coin" }
```

* `LENS_ENTITY(Coin)` makes the type known by name, so the game can make coins with `scene.spawnType("Coin")`, and a scene file could say `{ "type": "Coin" }`.
* `onUpdate` poses the coin from `time()` (120 degrees a second): the same time always gives the same picture, which makes screenshots repeatable.
* **A trigger.** A coin is a collider with `trigger = true` (step 4). Triggers block nothing, so the ball can pass through, but the engine tells both entities when they begin to overlap:
  `onTriggerEnter(other)`. `other` is the `EntityId` of the ball.
* `scene().get<Player>(other)` finds the `Player` *object* of that entity. It is null if the other entity is something else (nothing else can touch a coin here, but this is the safe habit).
* `destroy()` removes the coin after every entity has run this frame. Never delete things from inside their own hooks.

## Step 4: the rules and the screen

Now the part that belongs to *no entity*: building each round, counting, the clock, the screen and the keys of the game. That is the **`Game`**.

**`game.cpp`**

```cpp
#include <lens/lens.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "player.hpp"

namespace {

    constexpr int coinCount = 8;
    constexpr float arenaHalfSize = 8.5f;   // coins are placed inside the walls
    constexpr double timeLimit = 30.0;      // seconds to collect them all
    constexpr float playerRadius = 0.5f;

} // namespace

// The rules and the screen of Coin Dash. Everything that belongs to no single entity is here.
class CoinDashGame final : public Lens::Game {
public:
    // "--seed 7" makes the coins land in the same places every time.
    size_t onOption(const char* const* arguments, size_t count) override
    {
        if (std::string(arguments[0]) == "--seed" && count >= 2) {
            seed_ = static_cast<unsigned>(std::atoi(arguments[1]));
            return 2;   // the option and its value
        }
        return 0;       // not ours
    }
    [[nodiscard]] const char* usage() const override { return "  --seed N            where the coins land (default: different every time)\n"; }

    void onStart(Lens::Engine& engine, const Lens::GameInfo&) override
    {
        engine_ = &engine;
        random_.seed(seed_ != 0 ? seed_ : std::random_device{}());

        defineActions();
        makeAssets();
        startRound();
    }

    void onUpdate(double deltaTime) override
    {
        Lens::Actions& actions = engine_->actions();
        if (actions.wasPressed(quit_)) engine_->requestQuit();
        if (actions.wasPressed(restart_)) startRound();

        Lens::Scene& scene = engine_->scene();
        const Player* player = scene.get<Player>(player_);
        if (player != nullptr && state_ == State::Playing) {
            elapsed_ += deltaTime;
            if (player->coins() > coinsSeen_) {        // a coin was collected since the last frame
                coinsSeen_ = player->coins();
                engine_->audio().play(beep_);
            }
            if (coinsSeen_ >= coinCount) state_ = State::Won;
            else if (elapsed_ >= timeLimit) state_ = State::Lost;
        }
        drawHud();
        drawColliders();
    }

private:
    enum class State { Playing, Won, Lost };

    void defineActions()
    {
        Lens::Actions& actions = engine_->actions();
        moveX_ = actions.define("move_x", Lens::ActionKind::Axis, "move sideways",
                                {{Lens::Key::D, +1}, {Lens::Key::A, -1}, {Lens::Key::Right, +1}, {Lens::Key::Left, -1}, {Lens::GamepadAxis::LeftX, +1}});
        moveY_ = actions.define("move_y", Lens::ActionKind::Axis, "move up and down the screen",
                                {{Lens::Key::S, +1}, {Lens::Key::W, -1}, {Lens::Key::Down, +1}, {Lens::Key::Up, -1}, {Lens::GamepadAxis::LeftY, +1}});
        restart_ = actions.define("restart", Lens::ActionKind::Button, "new round", {Lens::Key::R, Lens::GamepadButton::Y});
        quit_ = actions.define("quit", Lens::ActionKind::Button, "quit", {Lens::Key::Escape, Lens::GamepadButton::Back});
    }

    void makeAssets()
    {
        Lens::Assets& assets = engine_->assets();

        ballMesh_ = assets.createMesh(Lens::makeSphere(playerRadius), "ball");

        Lens::MaterialDesc ball;
        ball.baseColor = Lens::Color::fromHex(0x3070E0).toLinear();   // a colour from a hex code is sRGB; materials want linear light
        ball.roughness = 0.3f;
        ballMaterial_ = assets.createMaterial(ball, "ball");

        Lens::MaterialDesc coin;
        coin.baseColor = Lens::Color::fromHex(0xF0B020).toLinear();
        coin.metallic = 1.0f;
        coin.roughness = 0.25f;
        coin.emissive = Lens::Color{0.3f, 0.2f, 0.0f};                // a little glow of its own
        coinMaterial_ = assets.createMaterial(coin, "coin");

        // A sound made from numbers, so the tutorial needs no sound file: a short rising two-note beep.
        constexpr uint32_t sampleRate = 44100;
        std::vector<float> samples(sampleRate / 6);
        for (size_t i = 0; i < samples.size(); ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
            const float frequency = i < samples.size() / 2 ? 880.0f : 1320.0f;
            const float fade = 1.0f - static_cast<float>(i) / static_cast<float>(samples.size());
            samples[i] = 0.25f * fade * std::sin(2.0f * Lens::pi * frequency * t);
        }
        beep_ = assets.createSound(1, sampleRate, samples.data(), samples.size(), "beep");
    }

    // (Re)builds the round: the player in the middle, the coins in random places.
    void startRound()
    {
        Lens::Scene& scene = engine_->scene();

        // Remove what the last round left. Game hooks run after the entities, so destroying at once is safe here.
        if (scene.exists(player_)) scene.destroy(player_);
        for (const Lens::EntityId coin : coins_) {
            if (scene.exists(coin)) scene.destroy(coin);
        }
        coins_.clear();

        Player& player = scene.spawn<Player>("Player", moveX_, moveY_, 6.0f);   // the arguments after the name go to Player's constructor
        player_ = player.id();
        scene.setMesh(player_, ballMesh_, ballMaterial_);
        scene.setCollider(player_, Lens::Collider{.shape = Lens::ColliderShape::Sphere, .size = {playerRadius, 0.0f, 0.0f}});
        player.transform().position = {0.0f, playerRadius + 0.1f, 0.0f};        // a hair above the floor, so it does not rub on it

        std::uniform_real_distribution<float> place(-arenaHalfSize, arenaHalfSize);
        while (static_cast<int>(coins_.size()) < coinCount) {
            const Lens::Vec3 position{place(random_), 0.6f, place(random_)};
            if (length(position - player.transform().position) < 2.5f) continue;   // not on top of the player

            const Lens::EntityId coin = scene.spawnType("Coin", "Coin");           // the type registered by LENS_ENTITY in coin.cpp
            scene.setMesh(coin, engine_->assets().cube(), coinMaterial_);
            scene.setCollider(coin, Lens::Collider{.shape = Lens::ColliderShape::Sphere, .size = {1.2f, 0.0f, 0.0f}, .trigger = true});
            scene.transform(coin).position = position;
            scene.transform(coin).scale = {0.5f, 0.5f, 0.1f};                      // a flat slab that turns: a coin
            coins_.push_back(coin);
        }

        state_ = State::Playing;
        elapsed_ = 0.0;
        coinsSeen_ = 0;
    }

    // The engine does not draw colliders by itself. With --devtools this does, using the engine's debug drawing (green: solid, yellow: triggers).
    void drawColliders()
    {
        Lens::DebugDraw& debug = engine_->debug();
        if (!debug.enabled()) return;   // the developer tools are off: do not even do the work

        Lens::Scene& scene = engine_->scene();
        scene.forEach([&](Lens::EntityId entity) {
            const Lens::Collider* collider = scene.component<Lens::Collider>(entity);
            if (collider == nullptr) return;

            const Lens::Transform world = scene.worldTransform(entity);
            const Lens::Color color = collider->trigger ? Lens::Color::yellow() : Lens::Color::green();
            const Lens::Vec3 centre = world.position + world.rotation * (collider->offset * world.scale);

            if (collider->shape == Lens::ColliderShape::Box) {
                Lens::Transform box = world;
                box.position = centre;
                debug.box(box, collider->size, color);                          // halfExtents are scaled by the transform's scale
            } else if (collider->shape == Lens::ColliderShape::Sphere) {
                const float largest = std::max({world.scale.x, world.scale.y, world.scale.z});   // a sphere takes the largest scale
                debug.sphere(centre, collider->size.x * largest, color);
            }
        });
    }

    void drawHud()
    {
        Lens::Canvas& ui = engine_->canvas();
        const int collected = coinsSeen_;
        const double left = std::max(0.0, timeLimit - elapsed_);

        char line[64];
        ui.rect({16, 16, 240, 76}, Lens::Color::black().withAlpha(0.5f));
        std::snprintf(line, sizeof line, "Coins %d/%d", collected, coinCount);
        ui.text({28, 22}, line, {.size = 28, .color = Lens::Color::fromHex(0xF0B020)});
        std::snprintf(line, sizeof line, "Time %4.1f", left);
        ui.text({28, 54}, line, {.size = 28, .color = left < 8.0 ? Lens::Color::red() : Lens::Color::white()});

        if (state_ == State::Playing) return;

        const char* title = state_ == State::Won ? "YOU WIN!" : "TIME IS UP";
        const char* hint = "R: play again   Esc: quit";
        const Lens::TextStyle big{.size = 72, .align = Lens::TextAlign::Center};
        const Lens::TextStyle small{.size = 28, .align = Lens::TextAlign::Center};
        const Lens::Vec2 middle{ui.size().width / 2, ui.size().height / 2};
        const Lens::Size room = ui.measure(title, big);
        ui.rect({middle.x - room.width / 2 - 30, middle.y - 50, room.width + 60, 170}, Lens::Color::black().withAlpha(0.6f));
        ui.text({middle.x, middle.y - 40}, title, big);
        ui.text({middle.x, middle.y + 60}, hint, small);
    }

    Lens::Engine* engine_{nullptr};
    std::mt19937 random_;
    unsigned seed_{0};

    Lens::ActionHandle moveX_, moveY_, restart_, quit_;
    Lens::MeshHandle ballMesh_;
    Lens::MaterialHandle ballMaterial_, coinMaterial_;
    Lens::SoundHandle beep_;

    Lens::EntityId player_;
    std::vector<Lens::EntityId> coins_;
    State state_{State::Playing};
    double elapsed_{0.0};
    int coinsSeen_{0};
};
LENS_GAME(CoinDashGame);
```

Read it in the order the engine calls it.

**`onOption` and `usage`.** The command line may carry `--seed 7`. The engine does not know it, so it asks the game. We return 2 (the option and its value) when it is ours. `--help` shows `usage()`.
With a seed, the coins land in the same places every time: handy for testing and screenshots.

**`onStart`** runs once, when the engine and the startup scene (`level.json`) exist.

* `defineActions` gives names, descriptions and **default bindings** to what the player can do. An axis adds up its bindings: `{Key::D, +1}` pushes it to +1 when held, `{Key::A, -1}` to -1,
  and the gamepad stick adds in. The descriptions are what the developer tools show as the list of controls. The player's own choices, if any, are read from the settings file and replace the defaults.
* `makeAssets` makes what the game draws with: a sphere mesh (`makeSphere` makes the vertices, `createMesh` puts them on the GPU), two materials (note `toLinear()`: hex colours are sRGB, but materials
  want linear light), and a **sound** made from numbers, so the tutorial needs no sound file.
* `startRound` builds the round (and is called again for a restart).

**`startRound`** shows the three ways of making entities:

1. `scene.spawn<Player>("Player", moveX_, moveY_, 6.0f)`: an entity with a `Player` object, whose constructor gets the arguments after the name. It returns the object, and the object knows its `id()`.
2. `scene.setMesh`, `scene.setCollider`: give an existing entity parts. The player gets a **sphere** collider, which `move` needs. Its centre is at height `radius + 0.1`, so it hovers a hair above the floor and does not rub on it.
3. `scene.spawnType("Coin", "Coin")`: an entity with the object of a type **registered by name** (the `LENS_ENTITY` in `coin.cpp`); game.cpp does not even see the `Coin` class. The coin gets a mesh (the
   built-in cube, squashed into a slab by `scale`), a **trigger** sphere collider, and a place.

Before building, it destroys what is left from the last round. Game hooks run after all entities have run, so `scene.destroy()` (immediate) is safe here; inside an entity, use `destroy()`.

**`onUpdate`** runs every frame after every entity:

* the quit and restart **actions**;
* the rules: the player object is found with `scene.get<Player>(player_)`; the time counts up; when `coins()` is higher than the last frame, a coin was collected, so play the beep; all coins means
  **won**, time up means **lost**. (The game only *looks* at the player's count. Nothing in the player knows about the rules.)
* `drawHud`, because the canvas is **immediate**: everything is drawn again every frame.

**`drawColliders`** is a developer aid. The engine does not draw colliders for you, but `engine->debug()` draws lines and shapes for one frame, and only while the developer tools are on
(`--devtools`). So the function returns at once when `debug.enabled()` is false. Green shapes are solid, yellow ones are triggers. (The shapes live for one frame: they appear in the window,
not in a `--screenshot`.)

**`drawHud`** uses the canvas: `rect` for a translucent panel, `text` for the lines, and on the end of a round a centred message. `measure` tells how wide the message is, so the box can be drawn around it.
Positions are in screen units from the top left; the message is placed from `ui.size()`, so it stays centred when the window is resized.

> **Why is there no `onShutdown`?** You may want to release your assets there. You do not need to: the engine frees everything when it is destroyed. And careful: `--screenshot` is made *after*
> `onShutdown`, and an asset that was released is not drawn, so a game that releases its meshes there gets screenshots without them.

## Step 5: sound

The beep is made in `makeAssets` and played in `onUpdate`:

```cpp
// A sound made from numbers, so the tutorial needs no sound file: a short rising two-note beep.
constexpr uint32_t sampleRate = 44100;
std::vector<float> samples(sampleRate / 6);
for (size_t i = 0; i < samples.size(); ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
    const float frequency = i < samples.size() / 2 ? 880.0f : 1320.0f;
    const float fade = 1.0f - static_cast<float>(i) / static_cast<float>(samples.size());
    samples[i] = 0.25f * fade * std::sin(2.0f * Lens::pi * frequency * t);
}
beep_ = assets.createSound(1, sampleRate, samples.data(), samples.size(), "beep");
```

`createSound(channels, sampleRate, samples, frameCount, name)` takes floats from -1 to 1. A real game would load a file with `assets.loadSound("coin.ogg")`; everything else would be the same.
`audio().play(beep_)` plays it flat (the same in both ears). In a headless run there is no sound device and the sound simply "plays" silently.

## Step 6: run it

```sh
cmake --build build
./build/coindash                       # play: W A S D or the arrows (or a gamepad's left stick); R new round; Esc quit
./build/coindash --seed 7              # the same coins every time
./build/coindash --devtools            # the overlay, the list of controls, and the colliders drawn (green: solid, yellow: triggers)
./build/coindash --msaa 4              # smoother edges
./build/coindash --headless --seed 7 --fixed-time 1 --frames 20 --screenshot coindash.png    # a picture, no window
```

Play a few rounds. With `--devtools` you also see the overlay (frame times, memory, the list of controls made from your actions' descriptions) and the colliders drawn by `drawColliders`: the ball's
(green) and the coins' triggers (yellow).

### What you built, in Lens terms

| Piece | Where |
|---|---|
| The program is configured by data | `lens.json`, `level.json` |
| Behaviour of one thing | `Player`, `Coin` (entities) |
| Behaviour of no thing | `CoinDashGame` (rules, HUD, round building, keys) |
| What the player can do, rebindable | actions `move_x`, `move_y`, `restart`, `quit` |
| What touches what | colliders, a trigger, `Physics::move`, `onTriggerEnter` |
| What the player sees | materials, lights, the canvas |
| What the player hears | a synthesised sound, `Audio::play` |
| No `main`, no loop, no window code | the engine |

## Exercises

Each uses something from a chapter you have read.

1. **A wider arena, or obstacles.** Add boxes to `level.json` with `"collider": {}`. The ball slides around them. (Chapter 4, 9)
2. **Falling crates.** Give a box `"rigidBody": { "type": "dynamic" }` with a `"collider": {}` and place it a few metres above the floor, and give the floor a static body. The ball is *kinematic*: add
   `"rigidBody": { "type": "kinematic" }` to it with `setRigidBody` and it pushes the crates. (Chapter 9)
3. **A lamp that follows the player.** A `PointLight` on a new entity, parented under the player: `scene.create("Glow").setPointLight({.color = {1, 0.8, 0.5}, .radius = 6}).setParent(player_, false)`. (Chapter 4, 7)
4. **Let the player rebind the keys.** In `onUpdate`, when `T` is pressed call `engine_->actions().startRebind(restart_, 0)`, and draw "Press a key..." while `rebinding()`; save with `engine_->saveSettings()`. (Chapter 8, 12)
5. **Settings keys.** Make `F5` and `F9` save and load the settings, and `3` cycle vsync, like Collector. (Chapter 12)
6. **A real sound and music.** Load `coin.ogg` and a streamed `theme.ogg`; `audio().playMusic(theme)`. (Chapter 10)
7. **Levels.** Count rounds won and place more coins each time. Show it on the HUD.
8. **A turret.** Write a `Turret` entity (chapter 5) that looks at the player with `Quat::lookRotation` and shoots a dynamic sphere with `addImpulse`. If it hits the player (an `onCollisionEnter`), lose.
9. **Test it.** Write a test like the one in [chapter 13](13-debugging-and-testing.md#testing-your-game): make a null-backend engine, spawn a `Player` and a `Coin`, press `D` with the input sink and step frames
   until the coin is gone.

When you are done with the tutorial, read **Collector** (`games/collector/`): the same ideas in a game of a more complete shape, with a rules library that does not depend on the engine, a HUD, real
sounds and music, crates that fall (rigid bodies), and settings keys.
