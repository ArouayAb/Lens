# Physics: colliders, queries, moving a character, and what touches what

Lens has the first two levels of physics: it knows where things are (**queries**) and it keeps a character from walking through things (**collision and kinematic
movement**). Nothing falls or is pushed by itself: that is rigid bodies, which come later. Everything works on the `Collider` part of entities, in the state they are in
now, with no simulation behind it.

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

## The fixed step

`Entity::onFixedUpdate()` is called before `onUpdate`, at a fixed interval (`ClockConfig::fixedStep`, 1/60 s), as many times as the time that passed asks for and at most
`maxFixedSteps` (8) per frame: a game that cannot keep up runs slower instead of spending more and more time catching up. `fixedDeltaTime()` is the interval. For what has to behave the same at
any frame rate. (The events are once a frame, not once a step.)

## Seeing it

While the developer tools and the debug shapes are on (key 9 in Collector), every collider is drawn: green for solid ones, yellow for triggers.

## How it works, and what it costs

- `PhysicsShapes` is pure geometry: a shape in the world (box with axes, or a segment with a radius for sphere and capsule), its **signed distance** (how far a point is, negative inside), and from
  that everything else. The distance to a convex shape is a convex function of the point, so the closest a segment comes to a shape is the minimum along it (found by narrowing in), a sphere or
  capsule overlaps a shape when that minimum is less than its radius, and a sweep moves the thing by the gap divided by how much it points at the shape, which is exact and never skips over
  anything. Boxes against boxes use the 15 separating directions. Rays use slabs, quadratics and the capsule's cylinder and ends.
- Every question looks at every collider (with the box around each as a first test). That is fast for hundreds of colliders and the place to add a grid or a tree if a game ever has thousands.
- Accuracy: positions of a closest point are found to about a thousandth of the length of the segment; distances much better (the error is second order).

## Not done, on purpose

Rigid bodies (gravity, mass, forces, stacking, joints), mesh and convex colliders, boxes that move along walls (a character is a sphere or a capsule), sweeps of boxes and capsules as queries
(`move` sweeps capsules), continuous collision for fast things (a sphere cast along the path does it), and a spatial index.
