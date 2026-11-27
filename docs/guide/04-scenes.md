# 4. Scenes and scene files

A **scene** is the set of entities in your world. You can fill it from a **scene file** (JSON, no C++), from code, or both. Most games use files for the things
that are *placed* (levels, cameras, lights, scenery) and code for the things that are *decided* (spawning enemies, the player).

## Loading a scene

* The **startup scene** named in `lens.json` is loaded for you before `Game::onStart`.
* From code: `engine->scene().loadFile("level2.json")` adds the file's entities to the scene and returns how many it made, or **-1** on error (`Lens::lastError()` says what and where).
  Loading does not clear the scene; destroy entities yourself if you are changing levels.
* From the command line, the demo programs take a scene or model: `./build/lens_demo my_scene.json`, and `./build/lens_inspect my_scene.json` lists what a scene contains
  (no GPU needed).

A first look at a whole scene file:

```json
{
  // comments with // are allowed
  "ambient": [0.25, 0.25, 0.3],
  "environment": { "sky": { "zenith": [0.2, 0.4, 0.9] } },
  "materials": [ { "name": "wood", "image": "textures/wood.png", "filter": "linear", "wrap": "repeat" } ],
  "sounds":    [ { "name": "hum", "file": "sounds/hum.ogg" } ],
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

The top-level keys are read in this order: `ambient`, `environment`, `materials`, `sounds`, `models`, `entities`. That is also the order in which things must be defined:
a material or sound must be listed **before** an entity that names it.

Paths are **relative to the scene file**. Any mistake gives an error with the file and the problem, for example `Scene file demo.json: unknown mesh 'dragon'`.

## Entities in a scene file

Every entry of `"entities"` makes one entity. All keys are optional.

| Key | Meaning |
|---|---|
| `"name"` | The entity's name. Names need not be unique; `scene.find(name)` returns the first match. |
| `"transform"` | `{ "position": [x, y, z], "rotation": [x, y, z], "scale": s or [x, y, z] }`. Rotation is three angles in **degrees** (about X, then Y, then Z). `scale` may be a single number for all three axes. |
| `"parent"` | The name of the entity to hang under (see [Hierarchy](#hierarchy)). |
| `"mesh"`, `"material"` | Draw a mesh with a material. Meshes you can name: `cube`, and any mesh you made with a name. Materials: `white` (the default), `checker`, and your own from `"materials"`. |
| `"camera"` | `{ "fov": 50, "near": 0.1, "far": 100 }`: makes it a camera. `fov` is the full vertical angle, in degrees. The camera is made the **active** one (the last one in the file wins; `"active": false` skips it). |
| `"light"` | The sun: `{ "direction": [x, y, z], "color": [r, g, b], "intensity": 0.75 }` |
| `"pointLight"` | A lamp: `{ "color": [r, g, b], "intensity": 4, "radius": 8 }` |
| `"lightProbeVolume"` | A box of light probes, baked with `engine->bakeLightProbes()`: `{ "size": [12, 4, 12], "count": [7, 3, 7], "intensity": 1 }` |
| `"spotLight"` | A lamp in a cone, along the entity's forward direction: `{ "color": [r, g, b], "intensity": 8, "radius": 15, "innerAngle": 20, "outerAngle": 35 }` |
| `"collider"` | A shape things can touch (see [Physics](09-physics.md#colliders)) |
| `"rigidBody"` | The engine simulates this entity (see [Physics](09-physics.md#rigid-bodies)) |
| `"audioSource"` | A sound from this entity (see [Audio](10-audio.md#audiosource-sound-on-an-entity)). |
| `"particleEmitter"` | A stream of particles from this entity: `rate`, `duration`, `maxParticles`, `lifetime` (`[min, max]`), `speed`, `spread` (degrees), `acceleration` `[x, y, z]`, `drag`, `size` (`[start, end]`), `colorStart` / `colorEnd` (`[r, g, b, a]`, linear light: above 1 glows with bloom), `blend` (`additive` or `alpha`), `seed`, `emitting`. See [Assets and lighting](07-assets-and-graphics.md#particles). |
| `"type"` | Give it the behaviour of an `Entity` class, by name. |
| *anything else* | Goes to the entity's object as a **setting**: a number, a text, or `[x, y, z]`. |

An entity with no `"type"` still exists and is drawn; it simply has no behaviour (floors, lights, scenery).

### Behaviour and settings

```json
{ "name": "Door", "mesh": "cube", "type": "Door", "openAngle": 90, "label": "Cellar", "pivot": [0.5, 0, 0] }
```

The entity gets a `Door` object (made with `LENS_ENTITY(Door)`). Its constructor receives the extra keys as `Properties`:

```cpp
explicit Door(const Lens::Properties& p)
    : openAngle_(static_cast<float>(p.number("openAngle", 90.0))),
      label_(p.text("label", "door")),
      pivot_(p.vec3("pivot", Lens::Vec3{0, 0, 0})) {}
```

A key that the entity does not read is ignored, and a key that is missing gives the default you wrote. There are exactly three kinds of setting: `number`, `text` and `vec3`
(a 3-number array). The types that come with the engine are listed in [chapter 5](05-entities-and-game.md#types-that-come-with-the-engine).

### Camera notes

From code, making an entity a camera does *not* make it the active camera: call `scene.setActiveCamera(entity)` (the entity needs camera settings).
A scene file does that for you. A scene with no active camera draws from a default view.

## Hierarchy

An entity can have a **parent**. Its `Transform` is then measured from the parent, not from the world: where it is, how it is turned and how big it is *relative to the
parent*, so it follows when the parent moves, turns or grows. A wheel is a child of its car: you move the car, and the wheel's own numbers (“one unit to the right”) stay the same.

In a scene file:

```json
{ "name": "Car",   "mesh": "cube", "transform": { "position": [10, 0, 0] } },
{ "name": "Wheel", "mesh": "cube", "parent": "Car", "transform": { "position": [1, 0, 0], "scale": 0.4 } }
```

The wheel is at x = 11 in the world. The parent must come **before** the child in the file (models are read first, then entities in order).

From code:

```cpp
const Lens::EntityId car   = scene.create("Car");
const Lens::EntityId wheel = scene.create("Wheel").setParent(car, /*keepWorld=*/false);   // its Transform is now relative to the car
scene.transform(wheel).position = {1, 0, 0};                                            // one unit along the car's own x axis
scene.transform(car).position   = {10, 0, 0};                                           // the wheel is at x = 11 in the world

Lens::Mat4 where      = scene.worldMatrix(wheel);       // exact: this is what is drawn
Lens::Transform world = scene.worldTransform(wheel);    // the same, split into position, rotation, scale
```

| Call | |
|---|---|
| `setParent(child, parent, keepWorld = true)` | With `keepWorld` the child's `Transform` is rewritten so it **stays where it is in the world**; with `false` the numbers are kept and it **jumps** to what they mean under the new parent. A null parent makes it a root again. Returns false (and `lastError()` says why) for an entity that does not exist or a loop. |
| `parent(e)`, `childCount(e)`, `children(e)` | Look around the tree. Children are in the order they were added. |
| `worldMatrix(e)`, `worldTransform(e)` | Where the entity is in the world. `worldTransform` is exact unless the parents' scales shear it; the matrix is always exact. |

* **Destroying an entity destroys everything below it**, children first, each with its own `onDestroy`.
* An entity with a mesh, light or camera is drawn, lit and seen from its **world** place. The direction of a directional light stays as written, in the world.
* Colliders and audio sources also follow the world place, so a collider on a child follows its parent.
* A **dynamic rigid body cannot have a parent** (the simulation owns its place).

## Models

A `.gltf` (with its files beside it) or `.glb` file is a **model**: meshes, materials and a hierarchy of nodes. In a scene file:

```json
"models": [ { "file": "models/tree.gltf", "name": "Tree", "transform": { "position": [0, 0, -3], "scale": 2 } } ]
```

or from code:

```cpp
Lens::ModelHandle tree = engine->assets().loadModel("models/tree.gltf");
if (!tree.valid()) { /* Lens::lastError() */ }
std::vector<Lens::EntityId> parts = engine->scene().instantiate(engine->assets(), tree, {.position = {0, 0, -3}}, "Tree");
```

`instantiate` makes a **root entity** (named `name`, or after the file) with the transform you give, and below it an entity for every node of the file, in the file's
own hierarchy. A node with several meshes gets one more entity per mesh. Moving, turning or scaling the root moves the whole model; destroying the root removes all of it.
The returned vector lists the new entities, root first. Entities in a scene file can hang under a model's root, or under one of its nodes by name (`"parent": "Tree"`);
a model cannot hang under an entity.

## Materials in a scene file

```json
"materials": [
  { "name": "wood", "image": "textures/wood.png", "mipmaps": true, "filter": "linear", "wrap": "repeat", "anisotropy": 16 },
  { "name": "gold", "baseColor": [1.0, 0.77, 0.34], "metallic": 1.0, "roughness": 0.25 },
  { "name": "glass", "baseColor": [0.7, 0.9, 1.0, 0.3], "alphaMode": "blend", "doubleSided": true },
  { "name": "lamp", "baseColor": [0.1, 0.1, 0.1], "emissive": [4.0, 3.2, 1.0] }
]
```

Every key is optional.

| Key | Meaning |
|---|---|
| `image` | The colour picture (PNG, JPEG, ...), read as sRGB. |
| `baseColor` | `[r, g, b]` or `[r, g, b, alpha]`: a factor multiplied with the picture. Without a picture, the surface *is* this colour. |
| `metallic`, `roughness` | 0 to 1. Metallic: 0 plastic/wood/stone, 1 bare metal. Roughness: 0 mirror, 1 chalk. |
| `metallicRoughness` | A picture: green is roughness, blue is metallic (the glTF convention). |
| `normal`, `normalScale` | A normal map (fake bumps) and how strong it is. |
| `occlusion`, `occlusionStrength` | A picture (red channel) of baked darkness in creases. |
| `emissive`, `emissiveImage` | Light the surface gives off by itself (linear values, like lights). |
| `alphaMode` | `"opaque"`, `"mask"` (cut out below `alphaCutoff`, 0.5 by default) or `"blend"` (transparent, drawn after the opaque things, far to near). |
| `doubleSided` | Draw the back of the triangles too (leaves, paper). |
| `mipmaps`, `filter`, `wrap`, `anisotropy` | How the picture is sampled: see [chapter 7](07-assets-and-graphics.md#textures). `wrap` is `"repeat"`, `"clamp"` or `"mirror"`, or a pair `["repeat", "clamp"]`. |

Pictures other than `image` and `emissiveImage` are read as *data*, not as colours.

## Lights, sky and ambient light

```json
"ambient": [0.25, 0.25, 0.3],
"environment": { "sky": { "zenith": [0.25, 0.45, 0.85], "horizon": [0.75, 0.85, 0.95], "ground": [0.25, 0.22, 0.2],
                          "sunDirection": [-0.5, -1, -0.3], "sunGlow": [1, 0.85, 0.6], "sunGlowStrength": 0.5, "intensity": 1 } }
```

* `"light"` is the **sun**: it shines in one direction everywhere, with a `color` and an `intensity`. The scene uses the first directional light it finds, and it casts shadows.
* `"pointLight"` shines in all directions from the entity's position and fades to nothing at `radius`. **At most 128** lights (point and spot together) are drawn at a time (the ones closest to the camera).
* `"spotLight"` shines in a cone from the entity's position along its forward direction (where a camera on it would look): full light inside `innerAngle`, fading to nothing at `outerAngle` (both half angles, in degrees, the inner one less), and nothing beyond `radius`. It casts no shadows yet.
* `"lightProbeVolume"` is a box (centred on the entity) with `count` probes along x, y and z (each at least 2); the light that bounced in the scene is baked into them by `engine->bakeLightProbes()` (see [Assets and lighting](07-assets-and-graphics.md#light-probes)).
* `"ambient"` is light that reaches everything, so nothing is pitch black.
* `"fog"` is `{ "color": [r, g, b], "density": 0.02, "start": 5, "heightFalloff": 0.1 }`: the air between the camera and what it sees (see [Assets and lighting](07-assets-and-graphics.md#fog)). No density, no fog.
* `"environment"` (opt-in) is a **sky**: made from colours (`"sky"`) or from an equirectangular Radiance picture (`{ "file": "sky.hdr", "intensity": 1 }`). It lights the scene from
  all around, shiny things reflect it, and it is the background. A scene has none unless it asks.
* Colours are `[red, green, blue]` in **linear light**: 1 is full brightness and larger values are allowed.
* Defaults: sun 0.75, ambient 0.25, which gives a surface facing the sun full brightness.

More in [chapter 7](07-assets-and-graphics.md#lighting).

## Working with entities from code

```cpp
Lens::Scene& scene = engine->scene();

Lens::EntityRef crate = scene.create("Crate");                              // an EntityRef: an id that remembers its scene
crate.setMesh(engine->assets().cube(), engine->assets().checkerMaterial())  // setters return the same ref, so they chain
     .setCollider({.shape = Lens::ColliderShape::Box})
     .attach<Spin>();                                                       // give it behaviour
crate.transform().position = {0, 2, 0};

Lens::EntityId id = crate;                      // an EntityRef converts to an EntityId

scene.exists(id);                               // false after it is destroyed
scene.find("Crate");                            // first entity with that name, or Lens::NullEntityId
scene.name(id); scene.entityCount();
scene.forEach([&](Lens::EntityId e) { /* every entity; do not create or destroy inside */ });

scene.destroyLater(id);                         // removed after every entity has run this frame (safe from inside hooks)
scene.destroy(id);                              // removed at once, with its children (not from inside an entity's own hook)
```

Parts are read and written by type: `scene.set(e, part)`, `scene.component<Part>(e)` (a pointer, null if absent), `scene.has<Part>(e)`, `scene.remove<Part>(e)`.
Shorter names exist for the usual ones: `setMesh`, `setCamera`, `setLight`, `setPointLight`, `setCollider`, `setRigidBody`, `setAudioSource`, each with `has...` and a getter.
A **pointer from `component<>()` or a `Transform&` stays valid only until entities or parts are created or destroyed**; do not keep them across frames, keep the `EntityId`.

`scene.setAmbient(color)`, `scene.setFog(fog)` and `scene.setEnvironment(handle)` set the world's light and air. `scene.activeCamera()` says which camera is drawn.

## Scene files are data, not a save format

Lens reads scene files; it does not write them. For saving a player's progress, write your own file (the settings file is for *settings* only, see [chapter 12](12-settings.md)).
