# Testing Lens

Tests are in four layers, from the smallest piece to the whole program. Every layer is its own executable, every test case in it is
its own CTest test, and every test carries the label of its layer.

| Layer | Folder | What it checks | Needs |
|---|---|---|---|
| **unit** | `tests/unit/` | One class at a time. The folders mirror `internal/` (and `include/lens/core/` for the math types): `internal/engine/SceneImpl.cpp` is tested in `tests/unit/engine/SceneImpl.test.cpp` | nothing; the Vulkan classes use a real GPU and skip without one |
| **integration** | `tests/integration/` | Several real classes together: scene, assets, entities, settings and renderer on the null backend, on a GPU without a window, and in a hidden window | nothing; GPU parts skip without one |
| **api** | `tests/api/` | What a user of Lens can do, written as a user would write it: only `include/lens/` and the shared library. One file per part of the API (`Engine`, `Scene`, `Assets`, `Components`, `Entity`, `Application`, `Hdr`, `Shadows`, `Environment`, `Input`, `Settings`, `Stats`, `DebugDraw`, `Api`) | nothing; picture tests skip without a GPU |
| **e2e** | `tests/e2e/` | The built programs, run as a user runs them and started by `tests/support/Process.hpp`: the hello program and Collector (run by the engine, with `--help`, `--frames`, `--screenshot`), `lens_inspect`, `lens_offscreen`, a golden picture of the demo scene, an installed Lens used by another project, both with its own `main` and as a game built with `lens_add_game`; also the library's exports (a CMake check) | nothing else (no shell, no Python); the golden picture needs a GPU |

Collector, the sample game, follows the same rule: `games/collector/tests/unit/{logic,game}/Foo.test.cpp` tests `games/collector/{logic,game}/Foo.*`.

Tests run with `LENS_LOG=off` (set by CMake), so the function logging of Debug builds (`docs/logging.md`) neither slows them nor fills a file.

## Running them

Each kind of test has a `mise` task:

| Task | What it runs |
|---|---|
| `mise run test` | everything |
| `mise run test:unit` | the unit tests |
| `mise run test:integration` | the integration tests |
| `mise run test:api` | the API tests |
| `mise run test:e2e` | the end-to-end tests |
| `mise run test:checks` | the check that every class has a test file |
| `mise run test:window` | the end-to-end tests that open windows (a display and a GPU; builds in `build-window`) |
| `mise run test:release` | everything on an optimised build with warnings as errors, logging off (`build-release`) |
| `mise run test:coverage` | line coverage of `internal/` by the unit tests |
| `mise run golden:update` | rewrite the golden picture from what the GPU draws now |

The tasks call the presets of `CMakePresets.json` (`debug`, `release`, `window`, `coverage`, `ci`), which are also what the CI and an IDE use. The same without mise:

```
cmake --preset debug && cmake --build --preset debug
ctest --preset debug                 # everything
ctest --preset unit                  # one layer: unit, integration, api, e2e, checks (window: with the window preset)
ctest --test-dir build -j8 -L unit   # the same, without presets
ctest --test-dir build -R "SceneImpl|scene"           # by name
build/tests/lens_unit_tests -tc="*find*"              # one executable directly, with doctest's own filters
```

Two checks run with the tests (label `checks`):

* **Every class has a test file.** `cmake/CheckTestFiles.cmake` fails when a file under `internal/` (or Collector's `logic/` and `game/`)
  has no test file at the same place, and when a test file belongs to nothing. A new class needs its test file in the same commit.
* **The library exports only its public entry points** (`cmake/CheckExports.cmake`).

### How test cases are registered

doctest lists the cases of each executable after it is built, and CMake makes one CTest test of each (named `<layer>: <case name>`).
A test that does not run exactly once and pass is a failure, so a name that cannot be found is never a silent pass. Consequences:

* **Case names must be unique** across an executable. (Two Collector cases once had the same name; the registration refused it.)
* **Tests run in parallel, one process each.** A test that writes a file uses `writeTempFile` or `uniqueName` (from `tests/support/TestResources.hpp`),
  which add a number to the name, so no two tests share a file.
* A case that needs something the machine may not have (a GPU, a display) **skips itself** with a message and returns; the macros
  `REQUIRE_GPU`, `REQUIRE_VULKAN_DEVICE`, `REQUIRE_WINDOW_GPU` (in `tests/support/`) do it in one line. Skipping is never a failure.

## Writing a test

* New class in `internal/x/Foo.cpp` → `tests/unit/x/Foo.test.cpp`. Start with `#include <doctest/doctest.h>`, then the header of the class, then
  what the test needs. Name cases as a sentence about the behaviour ("a destroyed entity stops existing, and a new entity in its slot has a different id").
* `tests/support/` holds what several files share: `NullWorld.hpp` (a device, assets, scene and renderer on the null backend), `VulkanFixture.hpp`
  (instance, GPU and allocator), `WindowFixture.hpp` / `HiddenWindow.hpp` (a window that is never shown), `GltfBuilder.hpp` (small glTF files),
  `Pixels.hpp`, `ApiHelpers.hpp`.
* Test the behaviour, with real values: a rough white metal under a head-on sun is exactly a quarter of the light, so the test says 137 (as sRGB),
  not "greater than zero".
* A test of a bug starts by failing. (`Scene::find` returned the newest entity of a name instead of the first, and a unit test found it.)

## Coverage

```
mise run test:coverage              # lines of internal/ that the unit tests run, per file; HTML in build-coverage/html/
cmake --preset coverage -DLENS_COVERAGE_LAYERS="unit;integration;api" && cmake --build --preset coverage --target coverage
```

Uses clang's source-based coverage (`llvm-cov` from Xcode's command line tools or LLVM). The unit tests alone run about 90 percent of the lines of
`internal/`. What is left is mostly code that needs a window system the unit tests do not open (macOS full screen, a display being lost) and branches
for other platforms.

## The golden picture

`tests/e2e/golden/demo_320x180.png` is the demo scene at time 1.0, drawn on the GPU. The test compares with a tolerance (`tests/support/ImageDiff.hpp`:
mean difference per channel and the share of pixels that differ a lot), because GPUs and drivers round differently. When a change to the look is
intended, let the test rewrite the picture and commit it with the change (the diff of the commit shows the new look):

```
mise run golden:update       # the e2e test with LENS_UPDATE_GOLDEN=1
```

## Tests that open windows

The self-tests of the testbed, of Collector and of the demo (`--selftest`) press their own keys, switch window modes (the screen is briefly filled) and fail on any
validation error. They are test cases like the others (`tests/e2e/window/`), but only built when asked for, because they need a display and flash the screen:

```
mise run test:window         # cmake --preset window, build, ctest --preset window
```

## Limits to be honest about

* The windowing code is checked with a window that is never shown. How full screen *feels*, and a real display going away, are only checked by hand.
* Linux and Windows have not run these tests yet (the CI workflow is written, and the first run will show what is missing). The tests are written for it: GPU
  and display parts skip, paths use the standard library, environment variables go through `tests/support/ScopedEnvironment.hpp`.
* The installed library does not carry the Vulkan loader with it yet (phase 10 in the roadmap); the install test says where the loader is.
