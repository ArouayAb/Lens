# Making things move: scripts and scenes

Lens has two layers for adding your own logic. Use the simplest one that does the job.

| You want to... | Use |
|---|---|
| place objects and attach existing behaviors | a **scene file** (JSON), no C++ |
| write a new behavior for objects | a **script** (a C++ class) |

## Scene files

A scene file lists entities. An entity has a name and any of these parts:

```json
{
  "materials": [ { "name": "wood", "image": "textures/wood.png" } ],
  "models":    [ { "file": "models/tree.gltf", "transform": { "position": [0, -1.25, -1] } } ],
  "entities": [
    {
      "name": "Crate",
      "mesh": "cube",
      "material": "wood",
      "transform": { "position": [0, 1, 0], "rotation": [0, 45, 0], "scale": 2 },
      "scripts": [ { "type": "Spin", "axis": [0, 1, 0], "speed": 90 } ]
    },
    { "name": "Eye",  "transform": { "position": [0, 1.5, 4] }, "camera": { "fov": 50 } },
    { "name": "Sun",  "light": { "direction": [-0.5, -1, -0.3] } }
  ]
}
```

* `rotation` is three angles in **degrees** (X, Y, Z). `scale` can be one number for all three axes.
* Meshes you can name: `cube`. Materials: `white`, `checker`, and your own from `"materials"`.
* Paths are relative to the scene file. Comments (`//`) are allowed.
* Every setting of a script (everything except `"type"`) goes to the script as a parameter.
* Mistakes give an error with the file name and the problem, for example
  `Scene file demo.json: unknown mesh 'dragon'`.

Load one with `./build/lens my_scene.json`, or render it without a window:
`./build/lens_headless --scene my_scene.json --time 2 --output out.png`.
`./build/lens_inspect my_scene.json` lists what it contains, and needs no GPU.

## Scripts

A script is a class with two optional functions. `onStart` runs once, `onUpdate` runs every frame.

```cpp
#include <lens/engine/ScriptRegistry.hpp>

using namespace Lens::Engine;

// Makes the entity slide up when W is held. Vec3, Angle, Quat... are Lens' own math types, see docs/conventions.md.
class Climber final : public Script {
public:
    explicit Climber(const ScriptParams& params) : speed_(static_cast<float>(params.number("speed", 1.0))) {}

    void onUpdate(ScriptContext& context) override {
        if (context.input.isDown(Lens::Platform::Key::W)) {
            context.transform().position.y += speed_ * static_cast<float>(context.deltaTime);
        }
    }

private:
    float speed_;
};
```

Register it under a name (once, at startup), and scenes can use it:

```cpp
application.scripts().add<Climber>("Climber");   // then: { "type": "Climber", "speed": 2 }
```

What a script can use through `ScriptContext`:

| | |
|---|---|
| `context.transform()` | this entity's position, rotation and scale; write to them to move it |
| `context.deltaTime`, `context.time` | seconds since the last frame, and since the start |
| `context.input` | keyboard and mouse: `isDown`, `wasPressed`, `mouseDeltaX()` ... |
| `context.scene` | create entities, find them by name, read or change their components |
| `context.assets` | meshes, materials and models |
| `context.self` | this entity |

Good habits:

* **Move with `deltaTime`** (`position += velocity * deltaTime`), so speed does not depend on the frame rate.
* Or compute the pose from `time` (as `Spin` and `Orbit` do): the same time always gives the same picture, which is handy for tests and screenshots.
* **Remove entities with `context.scene.queueDestroy(entity)`**, including `context.self`. The entity disappears after all
  scripts have run this frame, so nobody is deleted while still executing.

Scripts that come with the engine: `Spin` (axis, speed), `Orbit` (center, radius, speed, phase, bob, spin),
`FlyCamera` (moveSpeed, lookSensitivity; W A S D, Q/E, Shift, hold the right mouse button to look).

## Where things live

```
include/lens/engine/Script.hpp          Script, ScriptContext, ScriptParams
include/lens/engine/ScriptRegistry.hpp  registry, built-in scripts, updateScripts
include/lens/engine/SceneLoader.hpp     the scene file loader
```
