# 9. Physics

Lens has three levels of physics. Use only the ones your game needs.

| Level | What it gives you | Needs |
|---|---|---|
| **1. Queries** | Ask where things are: ray casts, overlap tests, "what is under the mouse?" | a `Collider` on the things |
| **2. Collision and kinematic movement** | A character that slides along walls, and events when things touch (`onTriggerEnter`, `onCollisionEnter`, ...) | colliders; a sphere or capsule collider on the character |
| **3. Rigid bodies** | Things that fall, bounce, stack and are pushed (simulated with Jolt Physics) | a `Collider` **and** a `RigidBody` |

Levels 1 and 2 work on the entities' colliders in the state they are in *now*; nothing is simulated. Level 3 is a simulation that moves the entities that ask for it. All the queries
keep working with level 3: a falling crate is where it is drawn.

The API is `engine->physics()` (in an entity: `physics()`), and the parts `Collider` and `RigidBody`.

## Colliders

A **`Collider`** is a part, like `MeshRenderer`. It is not drawn.

```cpp
Lens::Collider box;    box.shape = Lens::ColliderShape::Box;     box.size = {1, 2, 0.5f};      // half sizes: a box 2 wide, 4 tall, 1 deep
Lens::Collider ball;   ball.shape = Lens::ColliderShape::Sphere; ball.size = {0.5f, 0, 0};     // size.x is the radius
Lens::Collider hero;   hero.shape = Lens::ColliderShape::Capsule; hero.size = {0.4f, 0.5f, 0};  // radius, and half the straight part (stands along the entity's Y)
Lens::Collider zone = ball;  zone.trigger = true;                                              // passed through, but tells what touches it

scene.create("Crate").setCollider(box);
```

In a scene file: `"collider": { "shape": "box" | "sphere" | "capsule", "size": 0.5 or [x, y, z], "offset": [x, y, z], "trigger": false, "layer": 1, "mask": 4294967295 }`.

* **Shapes:** `Box` (`size` is the half width, height and depth; the default `0.5,0.5,0.5` is the unit cube, the size of the engine's cube mesh), `Sphere` (`size.x` is the radius) and `Capsule`
  (`size.x` is the radius, `size.y` is half the length of the straight part between the round ends).
* **Placed by the entity.** The shape is in the entity's own space, moved by `offset`, and goes where the entity's **world** place and scale are, so a collider on a child follows its parent.
  A box takes all of the scale; a sphere and a capsule take the **largest**, so they stay round. (A cube mesh scaled `{7, 0.1, 7}` with the default box collider gives a 7 x 0.1 x 7 floor.)
* **Triggers** block nothing: rays, sphere casts and `move` pass through them. Overlap tests find them, and they cause *trigger* events. A coin, a door's zone, the area of an explosion.
* **Layers and masks.** `layer` says which group a collider is in; `mask` says which groups it looks at (as bits: 1, 2, 4, 8, ...). Two colliders take notice of each other (events) only when
  **each is in a group the other looks at**. A query finds the groups in the mask it is given. `move` is stopped by the groups of its own collider's mask. By default everything is in group 1
  and looks at all.

```cpp
enum Group : uint32_t { Ground = 1, Player = 2, Enemy = 4, Pickup = 8 };

Lens::Collider player;  player.shape = Lens::ColliderShape::Capsule;  player.size = {0.4f, 0.5f, 0};
player.layer = Player;
player.mask  = Ground | Enemy;                    // walls and enemies stop it ...
Lens::Collider coin;    coin.trigger = true;      coin.layer = Pickup;
// ... the Pickup group is not in the player's mask, so move() does not stop at coins, and a trigger never blocks anyway.
```

## Queries

| Call | What it answers |
|---|---|
| `raycast(ray, maxDistance, mask, &hit)` | the nearest solid thing along a ray: the entity, the point, the normal (away from the surface) and the distance |
| `raycastAll(ray, maxDistance, mask, hits, capacity)` | everything along the ray, nearest first |
| `sphereCast(origin, radius, direction, maxDistance, mask, &hit)` | how far a sphere can go before it touches something: does this step, gap or doorway let a character of this size through? |
| `overlapSphere`, `overlapBox`, `overlapCapsule` | the entities whose colliders touch a shape (touching counts); triggers too |
| `overlaps(a, b)` | whether two entities' colliders touch, whatever their groups say |
| `screenRay(point, &ray)` | the ray from the camera through a point on the screen, for picking with the mouse |

```cpp
// What am I looking at?
Lens::RayHit hit;
const Lens::Transform eye = scene().worldTransform(id());
if (physics().raycast({eye.position, eye.forward()}, 50.0f, ~0u, &hit)) {
    scene().name(hit.entity);      // the entity
    hit.point; hit.normal;         // where, and which way the surface faces
    hit.distance;
}

// Click to pick: the mouse position is in window pixels; the ray wants screen units.
Lens::Ray ray;
const Lens::Vec2 mouse = engine->input().mousePosition() / engine->window()->contentScale();
if (physics().screenRay(mouse, &ray) && physics().raycast(ray, 100.0f, ~0u, &hit)) { /* the clicked entity is hit.entity */ }

// Who is within 5 metres?
Lens::EntityId near[16];
const size_t found = physics().overlapSphere(position, 5.0f, ~0u, near, 16);   // returns how many there are IN ALL, even if more than 16
for (size_t i = 0; i < found && i < 16; ++i) { /* near[i] */ }
```

Details that matter:

* The functions that give lists write at most `capacity` results and **return how many there are in all**: a result bigger than `capacity` is noticed, not silently cut.
* A ray that starts inside a collider hits it at distance 0.
* A ray's direction must have length 1 (rays from `screenRay` do); one with no direction, or with numbers that are not numbers, hits nothing.
* Rays, sphere casts and `move` pass through triggers; overlap tests find them.
* `screenRay` takes **screen units** (like the canvas), and is false without an active camera.

## Moving a character: `physics.move`

```cpp
physics().move(id(), {direction.x * speed * dt, 0, direction.y * speed * dt}, &result);
```

`motion` is a **distance** in the world, not a speed: multiply by the frame time yourself. The entity needs a **sphere or capsule** collider. It is stopped by solid colliders in the groups
of its mask (other than its own and those of entities below it in the hierarchy), and it **slides**: what is left of the motion after a touch goes along the surface, up to four touches (a
corner is two). If it starts inside something, it is pushed out. The entity's position is changed (in its parent's space when it has a parent). It stops a millimetre short of what it hit,
so the next move does not start touching.

`MoveResult` (pass `nullptr` if you do not care) says:

| Field | |
|---|---|
| `position` | where the entity is now, in the world |
| `moved` | how far it really moved: less than asked when something was in the way |
| `collided` | it touched something solid |
| `grounded` | it touched something facing up (a normal that points more up than sideways): it **stands on it** |
| `normal`, `entity` | the way the last thing it touched faces, and what it was |
| `contacts` | how many touches while moving (a corner is two) |

It returns false (and sets `lastError()`) for an entity without a sphere or capsule collider.

**Gravity and jumping are the game's** when you move a character this way: keep a vertical speed, move down by it, and when `grounded` is true, stop adding to it.

```cpp
void onUpdate() override
{
    const float dt = static_cast<float>(deltaTime());
    verticalSpeed_ -= 20.0f * dt;                                          // gravity
    Lens::MoveResult result;
    physics().move(id(), {direction.x * 5.0f * dt, verticalSpeed_ * dt, direction.y * 5.0f * dt}, &result);
    if (result.grounded) {
        verticalSpeed_ = 0.0f;
        if (actions().wasPressed(jump_)) verticalSpeed_ = 8.0f;
    }
}
```

`move` is **not stopped by dynamic rigid bodies** (a character walks into them and, being kinematic, shoves them away), but it is by static ones.

## Events: what touched this entity

Once a frame, after every entity has run `onUpdate`, the engine finds which colliders touch which and tells the entities:

| Hook | When |
|---|---|
| `onTriggerEnter(other)`, `onTriggerStay(other)`, `onTriggerExit(other)` | one of the two colliders is a trigger |
| `onCollisionEnter(other)`, `onCollisionStay(other)`, `onCollisionExit(other)` | neither is a trigger |

```cpp
class Hazard final : public Lens::Entity {
    void onCollisionEnter(Lens::EntityId other) override
    {
        if (scene().get<Player>(other) != nullptr) { /* hurt the player */ }
    }
};
```

* **Both** entities are told, each about the other. `Enter` is the first frame they overlap, `Stay` each frame after, `Exit` the first frame they do not.
* Exit also comes when the other entity was **destroyed** (`scene().exists(other)` is then false). Do not use `other` as if it were alive in `Exit`.
* Two colliders take notice of each other only if each is in a group the other looks at (see layers).
* A pair is only looked at when **at least one of the entities has an `Entity` object**, so scenery that only has colliders costs nothing here.
* Collision events report that the **shapes overlap**: nothing pushes them apart (except `move` for a character, or the simulation for rigid bodies). They carry no contact point or force.
* Events are sent **once per frame**, not once per physics step.

## The fixed step

`onFixedUpdate()` and the simulation of rigid bodies run in steps of a **fixed length**: `settings().physics.stepsPerSecond` (default 60, from 10 to 480). Every frame the engine adds the
real time that passed to what it owes, and runs as many steps as fit: two a frame at 30 fps, one at 60, usually none at 300 (the drawing then blends the last two states, see below).
Because every step has the same size, a body falls the same way at any frame rate. At most `ClockConfig::maxFixedSteps` (8) run in one frame; a game that cannot keep up runs slower instead of
falling further behind.

* `settings().physics.timeScale` (0 to 10) runs the physics and the fixed updates slower or faster than real time: 0.25 is slow motion, 0 pauses them. `onUpdate` and `time()` are not affected.
* The order in a frame: the fixed steps (for each: every entity's `onFixedUpdate`, then the simulation moves the bodies) → the bodies are drawn blended between their last two states →
  every entity's `onUpdate` → the touch events (once).

## Rigid bodies

A **`RigidBody`** on an entity that also has a **`Collider`** makes the engine simulate it. The collider is its shape.

```cpp
scene.create("Floor").setMesh(cube, mat).setCollider({.shape = Lens::ColliderShape::Box, .size = {10, 0.5f, 10}}).setRigidBody({.type = Lens::BodyType::Static});

scene.create("Crate").setMesh(cube, mat).setCollider({})
     .setRigidBody({.type = Lens::BodyType::Dynamic, .mass = 2.0f, .friction = 0.6f, .restitution = 0.2f})
     .transform().position = {0, 5, 0};

engine->physics().addImpulse(crate, {0, 5, 0});          // a hit: changes the speed by impulse / mass, at once
```

In a scene file: `"rigidBody": { "type": "static" | "dynamic" | "kinematic", "mass": 1, "friction": 0.5, "restitution": 0, "linearDamping": 0.05, "angularDamping": 0.05, "gravityScale": 1, "lockRotation": false, "continuous": false }`.

| Body type | Behaviour |
|---|---|
| **Static** | never moves: floors, walls, scenery. Other bodies hit it. |
| **Dynamic** | moved by the simulation: gravity pulls it, things push it, it bounces, slides and comes to rest. The simulation writes its place to the entity's `Transform` every frame. To put it somewhere (a respawn), set the `Transform`: the body goes there. **A dynamic body cannot have a parent.** |
| **Kinematic** | moved by **your code** (its `Transform`, or `physics.move`), and **pushes dynamic bodies out of its way**: a moving platform, a character. |

| Field | Meaning |
|---|---|
| `mass` | kilograms, for a dynamic body (more than 0) |
| `friction` | 0 slides forever, 1 grips; combined with the other body's |
| `restitution` | bounciness: 0 stays down, 1 comes back as fast as it fell |
| `linearDamping`, `angularDamping` | the share of speed lost each second without anything touching it (0 none, 1 stops at once) |
| `gravityScale` | 1 falls as everything does, 0 floats, -1 rises |
| `lockRotation` | never turns: stays upright, like a character |
| `continuous` | for small, fast things (bullets): checks the whole path between steps so it cannot tunnel through a wall; costs more |

* The values are read when the body is made; when the `RigidBody`, the `Collider` or the world scale changes, the body is made **again** and starts with no speed.
* Layers and masks decide which bodies meet (both must look at the other's group). A trigger that has a body is felt by nothing.
* A body is made at the next step; a push or speed set on an entity that has just got a `RigidBody` makes it at once.

### Pushing and reading bodies

| Call | |
|---|---|
| `setGravity(v)`, `gravity()` | default `(0, -9.81, 0)` m/s²; changing it wakes sleeping bodies |
| `addForce(e, f)` | newtons, for the **next step only**: apply it every fixed step (`onFixedUpdate`) to keep pushing |
| `addImpulse(e, i)` | a hit: the speed changes by `i / mass`, at once |
| `addTorque(e, t)` | turns it |
| `setVelocity`, `velocity` | metres per second |
| `setAngularVelocity`, `angularVelocity` | the axis, with the length in radians per second |
| `isSleeping(e)` | a body at rest sleeps and costs nothing until touched |

They return false, with a reason in `lastError()`, for an entity that is not a dynamic body. Reading gives zero.

### Smooth drawing

Between steps, the picture blends the last two states of every dynamic body, so at 144 fps a body simulated at 60 steps a second still looks smooth. What you read from the `Transform` in
`onUpdate` is what is drawn: up to one step behind the simulation. Before a body has had its first step, the entity is left where it is.

## Seeing colliders

Colliders are not drawn. The engine does not draw them for you, but it is a few lines with the debug drawing (`engine->debug()`, shown while the developer tools are on; see
[chapter 13](13-debugging-and-testing.md#drawing-for-the-developer-engine-debug)): walk the entities that have a `Collider` and draw a box or sphere at their world place, green for solid ones and
yellow for triggers. The [tutorial](14-tutorial-coin-dash.md) has a `drawColliders()` you can copy, and Collector draws its colliders on key `9`.

## Recipes

**A pickup zone:** a trigger collider and `onTriggerEnter`. **A door that opens near the player:** `overlapSphere` in `onUpdate`, or a trigger around it.
**A projectile:** a dynamic sphere with `continuous = true`, then `setVelocity`. **A moving platform:** a kinematic body whose `Transform` you move every `onFixedUpdate`.
**Shooting:** `raycast` from the camera with `forward()`, and `addImpulse` on `hit.entity` if it is a dynamic body. **A character that walks on a crate floor**: a capsule with `move`.
**Pushing crates with a character:** the character is `kinematic` (give it a `RigidBody` of that type) and moves with `move`.

## Limits and what is not done

* 4096 bodies by default (`physics.maxBodies`, from 16 to 50,000). A body that cannot be made (a dynamic body with no mass, a box with no size) is left out with a warning in the log, and the others carry on.
* Every query looks at every collider (with a bounding box as a first test): fast for hundreds of colliders, and the place to add a grid or tree if a game ever has thousands.
* Not done yet, on purpose: **joints** (hinges, springs, ropes), contact details in events (point, normal, force), mesh and convex colliders, boxes that slide along walls (a character is a sphere
  or capsule), box and capsule sweeps as queries, and a spatial index.
