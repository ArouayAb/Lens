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

## Code practices

How code is written in Lens, and why. Most of these were found the hard way (see `poc-decisions.md`, "Audit and refactoring").

**Structure**
* Layers: `include/lens/` is the public API (abstract interfaces, plain types); `internal/engine`, `internal/rhi` (rendering interface, with `vulkan/` and `null/`),
  `internal/platform`, `internal/util` are private. The renderer only knows the `rhi` interface. A class depends on the smallest interface it needs
  (`SettingsController` takes a `Window*` and a `RenderSettingsSink`, not GLFW and the renderer).
* Namespaces: `Lens` (public), `Lens::Internal`, `Lens::Rhi`. "Lens" is capitalized in text and in the namespace; lowercase only for the executable, targets and file names.
* One responsibility per class. A frame is a list of passes (`ShadowPass`, `ScenePass`, ...); a new render setting is a field of `RenderSettings`.
* Ownership is unique (`unique_ptr`, `Immovable`); members are declared in dependency order, so they are destroyed in the opposite order.
* A thing the user can name has one table, in one place: names of an enumeration in files (`EnumNames.hpp`), the settings that are written to the settings file
  (`graphicsFields` and `developerFields` in `SettingsImpl.cpp`), the parts an entity can have (`ComponentKind`). Add a value there, not another `switch`.

**Errors and the public boundary**
* Exceptions are used inside Lens and never cross the library boundary: every function of a public interface runs its body through `guarded()` /
  `guardedVoid()` (`util/Errors.hpp`), which turns an exception into a return value and a message for `Lens::lastError()`.
* Input that comes from a file is not trusted. A loader either loads a file or throws a message that names the file; it never reads outside what it was given.
  A new loader gets a case in `tests/integration/LoaderRobustness.test.cpp`.
* Every call into the engine comes from the thread that made it (`threading.md`); entry points that change something call `thread_.check(...)`.
* Handles carry a generation, and what you make or load you release (`assets.md`). Code that draws must cope with a handle that finds nothing (skip it, never throw).

**Small things**
* No bare numbers with a meaning: give them a name next to where they are used (`goodFrameMilliseconds`, `glClampToEdge`, `bytesPerPixel`).
* Use the helpers that exist instead of writing the expression again: `textOf(const char*)` (`util/Text.hpp`), `rgbaByteCount(w, h)` (`util/Pixels.hpp`),
  `readJsonFile` (`util/JsonFile.hpp`), `Lens::pi` (`core/Angle.hpp`).
* A function that does several jobs in a row is split by job (a scene file reader has one method per kind of entry). Aim for a function you can read on one screen.
* Comments say why, in plain words; they do not repeat the code. A comment that names the old way of doing something is deleted, not kept.
* `std::clamp`, `std::min` and `std::max` return references: put the result in a local before returning it through a macro or binding it to `auto&&`.
* A number read from a file into a C enum is read as a number first (an out-of-range enum value is undefined behaviour).

**Tests**
* Every file under `internal/` has a unit test file at the same place (`cmake/CheckTestFiles.cmake` fails otherwise). Test behaviour with real values, and start a bug fix with a failing test.
* Before a commit: `ctest --preset debug`, `cmake --workflow --preset release` (warnings are errors) and `cmake --workflow --preset sanitize` (AddressSanitizer and UndefinedBehaviorSanitizer) pass.
* The window tests are not in those runs, because they flash the screen. Run `ctest --preset window` (or `mise run test window`) after touching windows, the swapchain, or what a program prints.
* New state machines are written against an interface and tested with a recording fake (see `WindowModes`), so the awkward orders of events are tests and not guesses.

## Logging

The engine logs what is worth knowing about afterwards (a device chosen, a file loaded, settings applied, a caught error) with `LENS_LOG(level, "text {}", values)`,
in Debug builds only; see `docs/logging.md`. It does not trace every call: for that, use a debugger or a profiler.

## Folders are layers

(Decision #179, clarified on 2026-11-28.) A module's files go in sub-folders by what they are for, so that the folder tree shows the layers. **The dependency rule is light:** a component (a folder) may include its own files, those of its **siblings** (the folders on the same rank), and
those of lower layers; it may not include a higher layer. Siblings may use each other, so nothing has to be contorted to avoid a sibling include. The test files mirror the source folders. About 15 files is the most a folder holds: a folder over that is split by responsibility,
or listed with its reason in `cmake/structure_exceptions.txt`. This holds for the public headers and the tests too; when a path changes, every user of it is updated in the same step (the games, the examples, the tests), with no forwarding headers while the engine is 0.x.
Do not split into folders of two or three files: a layer should be something you can name.
The layers of each module, lowest first, are in `cmake/structure_layers.txt` (the one place they are written; `layers_are_one_way` checks the includes against it). Today that is `internal/engine` (24 folders in 9 ranks), `internal/rhi/vulkan`, `internal/platform`, `internal/util`, `internal/inspect` and the public headers `include/lens`; the tests mirror them (`tests/unit/...`, `tests/api/<area>/`, `tests/support/<purpose>/`).
