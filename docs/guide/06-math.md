# 6. Math and conventions

Lens has its own small math library, in `include/lens/core/` (`#include <lens/core/Math.hpp>`, also included by `<lens/lens.hpp>`). It has no dependencies: no graphics API,
no window, no third-party library. It is tested against GLM, but GLM is not needed to use it.

## The coordinate system

Get this in your head first; it decides how everything in the engine points.

* **Right-handed, Y up.** X points right, Y up, Z towards you. `cross(unitX, unitY) == unitZ`.
* **A camera looks down -Z.** That is what "forward" means for anything that faces somewhere: `transform.forward()` is `rotation * (0, 0, -1)`.
* **Rotations** are counter-clockwise when you look down the axis towards the origin (the right-hand rule). A positive turn around Y moves the forward direction (-Z) towards -X, which is a
  turn to the **left**.
* **Matrices are column-major** (`m[column][row]`; `data()` gives 16 floats the GPU can use as they are). In a product `a * b`, **`b` is applied first**.
* **2D / screen coordinates** (the window, the canvas, the mouse): origin **top-left**, **Y down**.
* **Depth** is 0 at the near plane and 1 at the far plane.
* **Units:** angles are an `Angle`, never a bare float. Distances are whatever your scene uses; meters is a good habit (the physics, with 9.81 m/s² gravity, thinks in meters).
  Scene files write angles in **degrees**.

```
        +Y (up)
         |
         |_____ +X (right)
        /
       /
     +Z (towards you)         the camera looks along -Z
```

## The types

| Type | What it is |
|---|---|
| `Vec2`, `Vec3`, `Vec4` | 2, 3 and 4 floats. `Vec2i`, `Vec3i`, `Vec4i` are the integer versions. `Point` is another name for `Vec2`. |
| `Angle` | an angle with its unit |
| `Size`, `SizeI`; `Rect`, `RectI` | a width and height; a rectangle (position + size). `I` is for pixels (integers). |
| `Color` | red, green, blue, alpha as floats |
| `Quat` | a 3D rotation |
| `Mat4` | a 4x4 matrix |

### Vectors

```cpp
Lens::Vec3 a{1, 2, 3}, b{4, 5, 6};
Lens::Vec3 c = a + b * 2.0f;          // + - * / work component by component, with a vector or a float
float d     = dot(a, b);              // the dot product is always the named function
Lens::Vec3 x = cross(a, b);           // perpendicular to both (right-handed)
float len   = length(a);              // and lengthSquared(a), distance(a, b)
Lens::Vec3 n = normalize(a);          // the zero vector stays zero, not NaN
Lens::Vec3 m = reflect(a, n);         // the mirror image at a surface with unit normal n
Lens::Vec3 lo = min(a, b), hi = max(a, b), cl = clamp(a, lo, hi);
Lens::Vec3 mid = Lens::lerp(a, b, 0.5f);              // t = 0 gives a, t = 1 gives b
a.xy();  Lens::Vec3::unitY();  Lens::Vec3::zero();  Lens::Vec3::one();   // helpers
```

Rules that keep the types predictable:

* **`Vec * Vec` is component-wise**. The dot product is `dot(a, b)`, never `*`.
* `==` compares exactly. For results of calculations use `approxEqual(a, b)` (a relative tolerance).
* Free functions are found through the vector's namespace, so `dot(a, b)` works unqualified with `Lens::` types.

### Angle

```cpp
Lens::Angle quarter = Lens::Angle::degrees(90);
Lens::Angle half    = Lens::Angle::radians(Lens::pi);
float deg = quarter.degrees();          float rad = quarter.radians();
Lens::Angle sum = quarter + half;       Lens::Angle twice = quarter * 2.0f;     float ratio = half / quarter;   // a ratio has no unit
float s = sin(quarter);                 float c = cos(quarter);                 // sin, cos, tan take an Angle
```

An `Angle` is stored as radians. You cannot accidentally pass degrees where radians are expected, because a bare float is not an angle.

### Quaternions (rotations)

A `Quat` is a 3D rotation. You rarely look at its four numbers; you build one and combine them.

```cpp
using namespace Lens;
Quat turn   = Quat::angleAxis(Angle::degrees(90), Vec3::unitY());   // 90 degrees around Y (the axis need not be unit length)
Quat tilt   = Quat::fromEuler(Angle::degrees(-20), Angle::degrees(45), Angle::degrees(0));   // X, then Y, then Z, about the fixed world axes
Quat facing = Quat::lookRotation(Vec3{1, 0, -1}, Vec3::unitY());    // makes -Z point along the direction

Vec3 ahead = turn * Vec3{0, 0, -1};          // rotate a vector: (-1, 0, 0)
Quat both  = turn * tilt;                    // combine: tilt is applied first, like matrices
Quat undo  = turn.inverse();                 // also conjugate(), normalized(), length()
Quat mid   = slerp(turn, tilt, 0.5f);        // smooth blend between two rotations
EulerAngles e = turn.toEuler();              // e.x pitch, e.y yaw, e.z roll, as Angles
```

Why not just three angles? Angles suffer from gimbal lock, are awkward to combine and do not blend smoothly. Store orientation as a `Quat` (that is what `Transform::rotation` is);
use Euler angles only for input and display. To turn something a little each frame:

```cpp
transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(90.0f * static_cast<float>(deltaTime())), Lens::Vec3::unitY()) * transform().rotation;
```

(Left-multiplying turns about the world axis; right-multiplying turns about the entity's own axis.)

### Matrices

```cpp
Mat4 model = Mat4::translation({0, 1, 0}) * Mat4::rotation(turn) * Mat4::scaling(Vec3{2});   // scale first, then rotate, then move
Vec3 world = model.transformPoint({1, 0, 0});          // applies translation too
Vec3 dir   = model.transformDirection({0, 0, -1});     // ignores translation
Mat4 back  = model.inverse();
Mat4 view  = Mat4::lookAt(eye, target, Vec3::unitY());
Mat4 proj  = Mat4::perspective(Angle::degrees(60), 16.0f / 9.0f, 0.1f, 100.0f);
```

You usually get matrices from the scene (`scene.worldMatrix(entity)`) rather than building them. `Transform::matrix()` is the same expression as the first line.

### Transform

`Lens::Transform` (`lens/scene/Components.hpp`) is what every entity has:

```cpp
struct Transform { Vec3 position{0,0,0}; Quat rotation{}; Vec3 scale{1,1,1}; };

transform.forward();  transform.right();  transform.up();    // the directions the entity faces
transform.matrix();                                          // local space -> world (or parent) space
Transform::fromMatrix(matrix);                               // split a matrix (assumes no shear and positive scale)
```

### Rect and Size

```cpp
Lens::Rect panel{10, 10, 200, 100};                    // x, y, width, height
if (panel.contains(mouse)) { /* ... */ }
Lens::Rect overlap = panel.intersection(other);        // also intersects(), united(), expandedBy(), translated(), center(), area()
Lens::Size size{1280, 720};                            // width, height; aspectRatio(), area(), isEmpty()
```

**`Rect` is half-open**: the minimum edges belong to the rectangle and the maximum edges do not. A `RectI` of width 10 holds exactly 10 pixels, and two rectangles that only touch along an
edge do not overlap. It is neutral about which way Y points, so it works for screen space and for a world with Y up.

### Color

```cpp
Lens::Color a{1.0f, 0.5f, 0.0f};                 // red, green, blue (alpha 1)
Lens::Color b = Lens::Color::fromHex(0x40C060);  // from a hex code: it is sRGB, as you see it
Lens::Color c = Lens::Color::fromBytes(64, 192, 96, 255);
Lens::Color d = Lens::Color::red().withAlpha(0.5f);   // black, white, red, green, blue, yellow, cyan, magenta, transparent
Lens::Color light = b.toLinear();                // sRGB -> linear light; toSrgb() goes back
```

Whether a colour is **sRGB** or **linear** depends on where it is used; the rule is easy: *things you see on screen as written (canvas text, debug lines) are sRGB;
things that carry light (lights, material colours, emissive, sky) are linear.* See [chapter 7](07-assets-and-graphics.md#colours).

## Ready-made shapes

`lens/core/Shapes.hpp` (header-only, compiled in your program) makes mesh and image data you can turn into assets:

```cpp
Lens::MeshData cube   = Lens::makeCube(1.0f);
Lens::MeshData sphere = Lens::makeSphere(/*radius=*/0.5f, /*segments=*/32, /*rings=*/16);
Lens::ImageData grid  = Lens::makeCheckerboard(/*size=*/256, /*cells=*/8);

Lens::MeshHandle ball = engine->assets().createMesh(sphere, "ball");
```

`MeshData` is a vector of `Vertex` (position, normal, uv, tangent) and a vector of `uint32_t` indices (three per triangle). `ImageData` is a width, a height and RGBA bytes.
Build any procedural mesh by filling those in yourself.
