# Conventions and the core math types

Everything in `include/lens/core/` has no dependencies: no graphics API, no window, no third-party library. Every other
part of Lens is built on it. `#include <lens/core/Math.hpp>` gives you all of it, and everything lives in the
namespace `Lens`.

## The coordinate system

* **Right-handed, Y up.** X points right, Y up, Z towards you. `cross(unitX, unitY) == unitZ`.
* **A camera looks down -Z** (that is what "forward" means for anything that faces somewhere).
* **Rotations** are counter-clockwise when you look down the axis towards the origin (the right-hand rule). A positive
  turn around Y moves the forward direction (-Z) towards -X, which is a turn to the left.
* **Matrices are column-major** (`m[column][row]`, `data()` gives 16 floats the GPU can use as they are). In a product
  `a * b`, **b is applied first**.
* **Depth is 0 at the near plane and 1 at the far plane** (Vulkan, Metal and Direct3D). Vulkan's clip-space Y points
  down, so the engine's `Camera::projection` flips it.
* **2D / screen coordinates** (windows, UI, pixels): origin top-left, Y down. `Rect` is neutral about this (see below).
* **Units:** angles are an `Angle` (never a bare float), distances are whatever the scene uses (meters is a good habit).
  Scene files write angles in **degrees**.

## The types

| Type | What it is |
|---|---|
| `Vec2`, `Vec3`, `Vec4` | 2, 3 and 4 floats. `Vec2i`, `Vec3i`, `Vec4i` are the integer versions (pixel positions, sizes). `Point` is just another name for `Vec2`. |
| `Angle` | an angle with its unit: `Angle::degrees(90)`, `Angle::radians(pi / 2)`, read back with `.degrees()` / `.radians()` |
| `Size`, `Rect` | a width and height, and a rectangle (position + size). `SizeI` and `RectI` for pixels. |
| `Color` | red, green, blue, alpha as floats from 0 to 1. Helpers for bytes, hex codes and sRGB. |
| `Quat` | a 3D rotation. Combine with `*`, rotate a vector with `quat * vec`. |
| `Mat4` | a 4x4 matrix: translation, scaling, rotation, `lookAt`, `perspective`, `orthographic`, `inverse` |

```cpp
Vec2 a{3, 4}, b{1, 2};
Vec2 c = a + b * 2.0f;               // operators work component by component
float d = dot(a, b);                  // the dot product is always the named function
float len = length(a);                // 5

Rect panel{10, 10, 200, 100};         // x, y, width, height
if (panel.contains(mouse)) { /* ... */ }
Rect overlap = panel.intersection(other);

Quat turn = Quat::angleAxis(Angle::degrees(90), Vec3::unitY());
Vec3 ahead = turn * Vec3{0, 0, -1};   // (-1, 0, 0)

Mat4 model = Mat4::translation({0, 1, 0}) * Mat4::rotation(turn) * Mat4::scaling(Vec3{2});
```

Rules that keep the types predictable:

* `Vec * Vec` is **component-wise**. The dot product is `dot(a, b)`, the cross product `cross(a, b)`.
* `==` compares exactly. For results of calculations use `approxEqual(a, b)`.
* **`Rect` is half-open:** the minimum edges belong to the rectangle, the maximum edges do not. A `RectI` of width 10 holds
  exactly 10 pixels, and two rectangles that only touch along an edge do not overlap. It uses `minX/maxX/minY/maxY`, which
  do not say which way Y points, so it works for screen space and for a world with Y up.
* Normalizing the zero vector gives the zero vector, not NaN.
* All of it is checked: `tests/unit/core/GlmReference.test.cpp` compares the results with GLM (used only there, as a reference).

## What belongs in `core`

The rule: **`core` knows nothing about GPUs, windows, files or scenes.** It holds small, dependency-free things every
layer needs: the math types above, plain data types (`Vertex`, `MeshData`, `ImageData`, with the procedural
`makeCube` / `makeCheckerboard`) and tiny utilities (`Immovable`). Reading image files needs stb and so lives in
`platform`; entities and components live in `engine`.

## Logging

Every function of `internal/` logs its start (with its arguments) and its end (with its result) at `trace`, `debug` or `info`, in Debug builds only; see `docs/logging.md`.
New code gets its macros from `tools/instrument_logging.py` (see `docs/logging.md`). The end is always the last thing a function does.
