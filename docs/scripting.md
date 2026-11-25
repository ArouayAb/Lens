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
  "ambient": [0.25, 0.25, 0.3],
  "materials": [ { "name": "wood", "image": "textures/wood.png", "filter": "linear", "wrap": "repeat" } ],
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
    { "name": "Sun",  "light": { "direction": [-0.5, -1, -0.3], "color": [1, 0.95, 0.9], "intensity": 0.75 } },
    { "name": "Lamp", "transform": { "position": [2, 1, 0] }, "pointLight": { "color": [1, 0.2, 0.1], "intensity": 4, "radius": 8 } }
  ]
}
```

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
  its default. At most 16 point lights are drawn at a time (the ones closest to the camera). The defaults (sun 0.75, ambient 0.25) give a surface
  facing the sun full brightness.
* Paths are relative to the scene file. Comments (`//`) are allowed.
* Every setting of a script (everything except `"type"`) goes to the script as a parameter.
* Mistakes give an error with the file name and the problem, for example
  `Scene file demo.json: unknown mesh 'dragon'`.

Load one with `./build/lens_demo my_scene.json`, or render it without a window:
`./build/lens_offscreen --scene my_scene.json --time 2 --output out.png`.
`./build/lens_inspect my_scene.json` lists what it contains, and needs no GPU.

## Scripts

A script is a class with two optional functions. `onStart` runs once, `onUpdate` runs every frame.

```cpp
#include <lens/lens.hpp>

// Makes the entity slide up when W is held. Vec3, Angle, Quat... are Lens' own math types, see docs/conventions.md.
class Climber final : public Lens::Script {
public:
    explicit Climber(const Lens::ScriptParams& params) : speed_(static_cast<float>(params.number("speed", 1.0))) {}

    void onUpdate(Lens::ScriptContext& context) override {
        if (context.input.isDown(Lens::Key::W)) {
            context.transform().position.y += speed_ * static_cast<float>(context.deltaTime);
        }
    }

private:
    float speed_;
};
```

Register it under a name (once, at startup), and scenes can use it:

```cpp
engine->registerScript<Climber>("Climber");   // then: { "type": "Climber", "speed": 2 }
```

What a script can use through `ScriptContext`:

| | |
|---|---|
| `context.transform()` | this entity's position, rotation and scale; write to them to move it |
| `context.deltaTime`, `context.time` | seconds since the last frame, and since the start |
| `context.input` | keyboard and mouse: `isDown`, `wasPressed`, `mouseDelta()` ... |
| `context.scene` | create entities, find them by name, read or change their components |
| `context.assets` | meshes, materials and models |
| `context.self` | this entity |

Good habits:

* **Move with `deltaTime`** (`position += velocity * deltaTime`), so speed does not depend on the frame rate.
* Or compute the pose from `time` (as `Spin` and `Orbit` do): the same time always gives the same picture, which is handy for tests and screenshots.
* **Remove entities with `context.scene.destroyLater(entity)`**, including `context.self`. The entity disappears after all
  scripts have run this frame, so nobody is deleted while still executing.

Scripts that come with the engine: `Spin` (axis, speed), `Orbit` (center, radius, speed, phase, bob, spin),
`FlyCamera` (moveSpeed, lookSensitivity; W A S D, Q/E, Shift, hold the right mouse button to look).

A script that is not registered by name can be attached from code: `scene.addScript<Climber>(entity, params)` or
`scene.create("Player").addScript<Climber>(...)`. The script object is allocated in your program and destroyed by it
(through `Script::destroy()`), never by the library's allocator.

## Where things live

```
include/lens/Script.hpp          Script, ScriptContext, ScriptParams
include/lens/Scene.hpp           the scene interface (Scene::loadFile reads scene files)
internal/engine/ScriptSystem.*        private: the registry, the built-in scripts, the per-frame update
internal/engine/SceneLoader.*         private: the scene file loader
```
