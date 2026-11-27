# Physics: colliders, queries, moving a character, what touches what, and rigid bodies

Lens has three levels of physics: it knows where things are (**queries**), it keeps a character from walking through things (**collision and kinematic movement**), and it can simulate
things that fall and are pushed (**rigid bodies**). The first two work on the `Collider` part of entities, in the state they are in now, with no simulation behind them; the third is a
simulation that moves the entities that ask for it.

## Colliders

A `Collider` is a part like `MeshRenderer` (`scene.setCollider(entity, ...)`, `scene.collider(entity)`, `{ "collider": {...} }` in a scene file). It is not drawn.

```cpp
Lens::Collider box;    box.shape = Lens::ColliderShape::Box;     box.size = {1, 2, 0.5f};      // half sizes: a box 2 wide, 4 tall, 1 deep
Lens::Collider ball;   ball.shape = Lens::ColliderShape::Sphere; ball.size = {0.5f, 0, 0};     // size.x is the radius
Lens::Collider hero;   hero.shape = Lens::ColliderShape::Capsule; hero.size = {0.4f, 0.5f, 0}; // radius, and half the straight part (standing along the entity's Y)
Lens::Collider zone = ball;  zone.trigger = true;                                              // passed through, but it tells what touches it
```

- **Placed by the entity.** The shape is in the entity's own space, moved by `offset`, and goes where the entity's *world* place and scale are (see `hierarchy`: a collider on
  a child follows its parent). A box takes all of the scale; a sphere and a capsule take the largest, so they stay round.
- **Triggers** block nothing: rays, sphere casts and `move` pass through them. Overlap tests find them, and they cause trigger events.
- **Groups.** `layer` says which group a collider is in, `mask` which groups it looks at (bits: 1, 2, 4, ...). Two colliders take notice of each other (events) only when each is in a
  group the other looks at; a query finds the groups of the mask it is given; `move` is stopped by the groups of its collider's mask. Everything is group 1 and looks at all by default.

## Queries: `engine->physics()` (in an entity: `physics()`)

| | |
|---|---|
| `raycast(ray, maxDistance, mask, &hit)` | the nearest solid thing along a ray: the entity, the point, the normal (away from the surface), the distance |
| `raycastAll(...)` | everything along the ray, nearest first |
| `sphereCast(origin, radius, direction, maxDistance, mask, &hit)` | how far a sphere can go: does a step, a gap, a doorway let a character of this size through |
| `overlapSphere`, `overlapBox`, `overlapCapsule` | the entities whose colliders touch a shape (touching counts), triggers too |
| `overlaps(a, b)` | whether two entities' colliders touch, whatever their groups say |
| `screenRay(point, &ray)` | the ray from the camera through a point of the screen (in the units of the canvas), for picking with the mouse |

The functions that give lists write at most `capacity` results and return how many there are in all. A ray that starts inside a collider hits it at distance 0. A ray's direction is
made length 1; one that has no direction, or numbers that are not numbers, hits nothing.

## Moving a character: `physics.move(entity, motion, &result)`

`motion` is a distance in the world (not a speed: multiply by the frame time). The entity needs a **sphere or capsule** collider. It is stopped by solid colliders in the groups of its
mask, other than its own and those of the entities below it, and it **slides**: what is left of the motion after a touch is what goes along the surface, up to four touches (a corner is
two). If it starts inside something it is pushed out. The entity's position is changed (in its parent's space when it has a parent). `MoveResult` says where it ended up, how far it moved, whether
it touched anything and what, the last normal, and `grounded` (a normal that points up more than sideways: it stands on it). It stops a very little (a millimetre) short of what it hit, so the
next move does not start touching.

```cpp
const Lens::Vec2 direction = actions.vector(moveX, moveY);                 // see input.md
engine->physics().move(player, {direction.x * speed * dt, 0, direction.y * speed * dt}, nullptr);
```

Gravity and jumping are the game's: move down by a speed you keep, and when `grounded` is true, stop adding to it.

## Events: what touched this entity

Once a frame, after every entity has run `onUpdate`, the engine finds which colliders touch which and tells the entities: `onTriggerEnter`, `onTriggerStay`, `onTriggerExit` when one of
the two is a trigger, `onCollisionEnter`, `onCollisionStay`, `onCollisionExit` when neither is (they report that the shapes overlap: nothing pushes them apart, except `move` for a
character). Both entities are told, each about the other. Exit also comes when the other one was destroyed (`scene.exists(other)` is then false). A pair is only looked at when at least
one of the entities has an object, so scenery with colliders and nothing else costs nothing here.

## The fixed step: physics that does not depend on the framerate

`Entity::onFixedUpdate()` and the simulation of the rigid bodies run in **steps of a fixed length** (`settings().physics.stepsPerSecond`, 60 by default, from 10 to 480). Every frame the engine
adds the real time that passed to what it owes, and runs as many steps as fit: at 30 fps that is two a frame, at 60 one, at 300 usually none (the drawing then blends the last two states, see
below). Because every step is the same size, a body falls the same way at any framerate. At most `ClockConfig::maxFixedSteps` (8) run in one frame: a game that cannot keep up runs slower instead of
spending more and more time catching up.

- `settings().physics.timeScale` (0 to 10) makes the physics and the fixed updates run slower or faster than real time: 0.25 is slow motion, 0 stops them. The entities' `onUpdate` and `time()` are not affected.
- The order in a frame: the fixed steps (for each: every entity's `onFixedUpdate`, then the simulation moves the bodies), then the bodies are drawn between their last two states, then `onUpdate`
  of every entity, then the touch events (once, not once a step). `fixedDeltaTime()` is the length of a step.

## Rigid bodies: `RigidBody`

A `RigidBody` on an entity that also has a `Collider` makes the engine simulate it, with Jolt Physics (a library, hidden inside the engine: none of its types are public).

```cpp
scene.create("Floor").setCollider(floor).setRigidBody({.type = Lens::BodyType::Static});
scene.create("Crate").setCollider(box).setRigidBody({.type = Lens::BodyType::Dynamic, .mass = 2.0f, .friction = 0.6f, .restitution = 0.2f});
engine->physics().addImpulse(crate, {0, 5, 0});      // a hit: changes the speed by impulse / mass, at once
```

- **Static** never moves (floors, walls). **Dynamic** is moved by the simulation: gravity pulls it, things push it, it bounces, slides and comes to rest, and its place is written to the entity's
  `Transform` every frame (to move it by hand, for a respawn, set the `Transform`: the body goes there). A dynamic body **cannot have a parent**: the body is made again without a place in the
  simulation (and a warning in the log) while it has one. **Kinematic** is moved by your code (its `Transform`, or `Physics::move`) and **pushes dynamic bodies out of its way**: a moving platform, a character.
- `mass` (kilograms), `friction`, `restitution` (bounciness), `linearDamping` and `angularDamping` (speed lost a second, as a share), `gravityScale` (0 floats, -1 rises), `lockRotation` (stays
  upright), `continuous` (checks the whole path between steps, for small fast things: it cannot pass through a wall).
- The body's shape is the entity's `Collider` (box, sphere, capsule, with its offset), sized by the entity's world scale **when the body is made**. When the `RigidBody`, the `Collider` or the scale
  changes the body is made again, and starts with no speed. Layers and masks decide which bodies meet, as everywhere (both must look at the other's group). A trigger that has a body is felt by nothing.
- **Reading and pushing** (`Physics`): `setGravity` / `gravity` (-9.81 m/s² down by default; changing it wakes sleeping bodies), `addForce` (newtons, for the next step only: apply it every fixed step to
  keep pushing), `addImpulse`, `addTorque`, `setVelocity` / `velocity`, `setAngularVelocity` / `angularVelocity`, `isSleeping` (a body at rest sleeps and costs nothing until touched). They fail with a
  reason for an entity that is not a dynamic body. A body is made at the next step, but a push or a speed set on an entity that has just got a `RigidBody` makes it at once.
- **The rest of the physics keeps working**: the entity's `Transform` is the truth, so rays, overlap tests, `move` and the touch events all see a falling crate where it is. `Physics::move` is
  **not stopped by dynamic bodies** (a character walks into them and, being a kinematic body, shoves them away) but is by static ones.
- **Smooth drawing.** Between steps the picture blends the last two states of every dynamic body (by how far the frame is into the next step), so at 144 fps a body moving at 60 steps a second
  still looks smooth. What you read from the `Transform` in `onUpdate` is what is drawn: up to one step behind the simulation. Before a body has had its first step the entity is left where it is.
- **Limits.** 4096 bodies by default (`physics.maxBodies`, up to 50,000, 4 KB of working memory each). A body that cannot be made (a dynamic body with no mass, a box with no size, no room) is left out with a warning in the log, and the others carry on.

## Seeing it

The engine does not draw colliders by itself. Collector draws them with `engine->debug()` while the developer tools and the debug shapes are on (key 9): green for solid ones, yellow for triggers. The user guide (`docs/guide/13-debugging-and-testing.md`) has a function that does it.

## How it works, and what it costs

- `PhysicsShapes` is pure geometry: a shape in the world (box with axes, or a segment with a radius for sphere and capsule), its **signed distance** (how far a point is, negative inside), and from
  that everything else. The distance to a convex shape is a convex function of the point, so the closest a segment comes to a shape is the minimum along it (found by narrowing in), a sphere or
  capsule overlaps a shape when that minimum is less than its radius, and a sweep moves the thing by the gap divided by how much it points at the shape, which is exact and never skips over
  anything. Boxes against boxes use the 15 separating directions. Rays use slabs, quadratics and the capsule's cylinder and ends.
- Every question looks at every collider (with the box around each as a first test). That is fast for hundreds of colliders and the place to add a grid or a tree if a game ever has thousands.
- Accuracy: positions of a closest point are found to about a thousandth of the length of the segment; distances much better (the error is second order).

## Not done, on purpose

Joints (hinges, springs, ropes), contact details in the events (the point, the normal, how hard: the events say that shapes touch), mesh and convex colliders, boxes that move along walls (a character is a sphere or a capsule), sweeps of boxes and capsules as queries
(`move` sweeps capsules), continuous collision for fast things (a sphere cast along the path does it), and a spatial index.
