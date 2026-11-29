# Testing Lens

Tests are in four layers, from the smallest piece to the whole program. Every layer is its own executable, every test case in it is
its own CTest test, and every test carries the label of its layer.

| Layer | Folder | What it checks | Needs |
|---|---|---|---|
| **unit** | `tests/unit/` | One class at a time. The folders mirror `internal/` (and `include/lens/core/` for the math types): `internal/engine/scene/SceneImpl.cpp` is tested in `tests/unit/engine/scene/SceneImpl.test.cpp` | nothing; the Vulkan classes use a real GPU and skip without one |
| **integration** | `tests/integration/` | Several real classes together: scene, assets, entities, settings and renderer on the null backend, on a GPU without a window, and in a hidden window | nothing; GPU parts skip without one |
| **api** | `tests/api/` | What a user of Lens can do, written as a user would write it: only `include/lens/` and the shared library. One file per part of the API (`Engine`, `Scene`, `Assets`, `Components`, `Entity`, `Application`, `Hdr`, `Shadows`, `Environment`, `Hierarchy`, `Canvas`, `Actions`, `Physics`, `Input`, `Settings`, `Stats`, `DebugDraw`, `Api`) | nothing; picture tests skip without a GPU |
| **e2e** | `tests/e2e/` | The built programs, run as a user runs them and started by `tests/support/process/Process.hpp`: the hello program and Collector (run by the engine, with `--help`, `--frames`, `--screenshot`), `lens_inspect`, `lens_offscreen`, `lens_stress` and `lens_profile_compare` (the profiling tools, see `docs/profiling.md`), a golden picture of the demo scene, an installed Lens used by another project, both with its own `main` and as a game built with `lens_add_game`; also the library's exports (a CMake check) | nothing else (no shell, no Python); the golden picture needs a GPU |

Collector, the sample game, follows the same rule: `games/collector/tests/unit/{logic,game}/Foo.test.cpp` tests `games/collector/{logic,game}/Foo.*`.

Tests run with `LENS_LOG=off` (set by CMake), so the log of Debug builds (`docs/logging.md`) neither slows them nor fills a file.

## Running them

Each kind of test has a `mise` task:

| Command | What it runs |
|---|---|
| `mise run test` | everything (except the window tests, below) |
| `mise run test unit` | one layer: `unit`, `integration`, `api`, `e2e` or `checks` |
| `mise run test window` | the end-to-end tests that open windows and change window modes (a display and a GPU; they flash the screen, so a normal run skips them) |
| `cmake --workflow --preset release` | configure, build and run everything on an optimised build with warnings as errors, logging off (`build-release`) |
| `cmake --workflow --preset profile` | the release build with the allocation counter on (`build-profile`): the tests that only make sense when allocations are counted run here (`util/AllocationCounter`, the per-scope counts). Run it when touching those; it is not for timing |
| `cmake --workflow --preset tsan` | the same with ThreadSanitizer (`build-tsan`): finds data races between the engine's threads. It cannot be combined with `sanitize`. Run it when touching code that runs on workers (the physics world) |
| `cmake --workflow --preset sanitize` | the same with AddressSanitizer and UndefinedBehaviorSanitizer: a memory error or undefined behaviour fails the test (`build-sanitize`) |
| `mise run golden:update` | rewrite the golden picture from what the GPU draws now |

The tasks call the presets of `CMakePresets.json` (`debug`, `release`, `sanitize`, `tsan`, `profile`), which are also what an IDE uses. The same without mise:

```
cmake --preset debug && cmake --build --preset debug
ctest --preset debug                 # everything
ctest --preset unit                  # one layer: unit, integration, api, e2e, checks, window
ctest --test-dir build -j8 -L unit   # the same, without presets
ctest --test-dir build -R "SceneImpl|scene"           # by name
build/tests/lens_unit_tests -tc="*find*"              # one executable directly, with doctest's own filters
```

Two checks run with the tests (label `checks`):

* **Every class has a test file.** `cmake/CheckTestFiles.cmake` fails when a file under `internal/` (or Collector's `logic/` and `game/`)
  has no test file at the same place, and when a test file belongs to nothing. A new class needs its test file in the same commit.
* **The library exports only its public entry points** (`cmake/CheckExports.cmake`).

### One verdict for all the presets, and a quiet build

`mise run verify` (`tools/verify.py`) configures, builds and tests debug, release and sanitize one after the other, and prints one line for each (`release  build ok, tests 1894/1894 ok (212s)`), then `verdict: all fine` or `FAILED`; the exit code is 1 if anything failed. One failing preset does not stop the others. A build that fails shows the compiler's errors (at most 8 lines, each once) and a test that fails is named (at most 5); the whole output of every step is in `build-logs/<preset>-<step>.log`. `mise run verify -- --presets debug,tsan,profile` chooses the presets, `--build-only` skips the tests. `mise run qbuild release` is the quiet build of one preset. The parsing is tested by `verify_script_works` (python3 `tools/test_verify.py`, label `checks`).

### Only the tests the change needs

`mise run check [tier]` (`tools/check.py`) reads git's diff (uncommitted, new) and runs the tests of the **areas** that changed, by the files the tests are written in (`tools/areas.json`: each area has the prefixes of its sources and of its tests; the folders of `internal/engine/` are areas of the same name, the public headers and the API tests join them). Tiers: `area` (the areas that changed), `dependents` (the default: and the areas that include them directly, found from the `#include` lines), `sanitize` (the same under the sanitizer) and `full` (`verify`: every required preset). A path that no area knows, or a change of the build (`cmake/`, `CMakeLists.txt`, the test support), runs the full tier and says so on the first line. The verdict is at most 20 lines: the areas, the dependents, `tests: N run, M failed` and the name of every failing test (the first 8, then a count); an area with no test (`tools`, the client) says that no test is mapped, and that is not a pass. Documents run nothing. Example: touching `internal/engine/lighting/LightTiles.cpp` runs 77 test cases in `area` and about 350 in `dependents`, of 1,860.

The map is checked by `check_script_works` (python `tools/test_check.py`): every source and test file must be in an area, `full` or `ignore`, so a new folder fails the check until it is mapped. The same test is the lint that a test that makes a folder in the temp folder gives it a unique name (`uniqueName`); the files that still do not are in `tools/temp_folder_baseline.txt` (ticket #201) and the lint fails for any new one.

### The map of the code

`docs/map.md` is generated (`mise run map`, `tools/codemap.py`) from the source tree and the areas of `tools/areas.json`: every area with its folders, its main types and the comment above each, the programs, and the tests that cover it (files and test cases). It has no date and is in sorted order, so the same tree gives the same file; `map_script_works` (`tools/test_codemap.py`) fails when the committed map is stale, so a change that adds a type is committed with the new map.

### How test cases are registered

doctest lists the cases of each executable after it is built, and CMake makes one CTest test of each (named `<layer>: <case name>`).
A test that does not run exactly once and pass is a failure, so a name that cannot be found is never a silent pass. Consequences:

* **Case names must be unique** across an executable. (Two Collector cases once had the same name; the registration refused it.)
* **Tests run in parallel, one process each.** A test that writes a file uses `writeTempFile` or `uniqueName` (from `tests/support/data/TestResources.hpp`),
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

## The golden pictures

`tests/e2e/golden/<tag>.png`: scenes drawn on the GPU by `lens_offscreen` (today `demo_320x180`, the demo at time 1.0, and `demo_t2_320x180`, at 2.5; add a scene by adding a line to `goldenScenes` in `GoldenPicture.test.cpp` and updating). The test compares with a tolerance (`tests/support/compare/ImageDiff.hpp`: the mean difference per channel and the share of pixels that differ a lot), because GPUs and drivers round differently. **When it fails it saves a heatmap** (`differenceHeatmap`: red where the pictures are far apart, a dark copy of the picture elsewhere) in the temporary folder and prints its path, so the difference is looked at and not guessed. A test makes a light move (the demo's sun) and checks that the compare fails and the heatmap marks the picture. A golden is rewritten **only** by the explicit command, and the diff of the commit shows the new look:

```
mise run golden:update       # the e2e golden tests with LENS_UPDATE_GOLDEN=1: rewrites every golden from what is drawn now
```

The inspection server has the same idea for a running engine: `assert.record` and `assert.image` (`telemetry.md`), with `compareImages` of `zoom/server/analyze`.

## Tests that open windows

The self-tests of the testbed, of Collector and of the demo (`--selftest`) press their own keys, switch window modes (the screen is briefly filled) and fail on any
validation error. They are test cases like the others (`tests/e2e/window/`, label `window`), but a normal test run skips them, because they need a display and flash the screen:

```
mise run test window         # ctest --preset window
```

## Limits to be honest about

* The windowing code is checked with a window that is never shown. How full screen *feels*, and a real display going away, are only checked by hand.
* Linux and Windows have not run these tests yet (there is no CI; the first build on each will show what is missing). The tests are written for it: GPU
  and display parts skip, paths use the standard library, environment variables go through `tests/support/process/ScopedEnvironment.hpp`.
* The installed library does not carry the Vulkan loader with it yet (phase 10 in the roadmap); the install test says where the loader is.

## The inspection server in the tests

The server (`zoom/server/`, the engine's side in `internal/engine/zoom/Zoom*Adapter.*`) is built when `LENS_INSPECT` is on, which is every preset except `release`: nothing of it is in a release binary. The test
`inspect_symbols_match_option` checks that with a symbol listing of the library, and the unit and integration tests of the server are not built when it is off (so the release run has fewer tests). The tests of the server
use real Unix sockets with a short folder name (`zoom/tests/support/InspectClient.hpp`: `SocketFolder` and `InspectClient`); the engine is driven by a thread of the test, as a game's loop would be.

**The strategy of the protocol's tests (#172):** (1) *the contract is generated from the method table*, with no case written for a method: `EngineContract.test.cpp` asks a null-backend engine for its methods (`hello`, `describe`) and sends every example (the result must fit the result schema, or the error must be one the method declared), sends every method params that do not fit (an unknown member, each required member as `null`: `bad_params`), and the same table is checked in the server's own tests by `checkExamples`; a new method is tested the day it is registered. (2) *Determinism*: the same scene and steps give the same `session.hash` (`EngineInspection.test.cpp`, and in the client's contract test). (3) *Behaviour per domain* lives with each method's ticket, with small hand-built scenes (a lamp turned on at frame N is found by `analyze.temporal`: `EngineThumbnails.test.cpp`). (4) *Robustness*: the framing, the parser and a connection with damaged input (`Connection.test.cpp`) and the damaged params of every method of the real table (`EngineContract.test.cpp`, never `internal`), both widened by `LENS_FUZZ_ROUNDS=20000 ctest --preset sanitize -R damaged`. (5) *The adapter agrees with `describe`*: the client's contract test (`zoom/client/tests/contract/Mcp.test.ts`) compares each MCP tool with what the engine describes (`tests/support/conformance.ts`; `tests/mcp/Conformance.test.ts` shows that it fails when they differ). The files are in the areas `zoom` and `zoom-client` of the map used by `check`.

## The structure check

`folders_are_layers` (label `checks`, `cmake/CheckFolderSizes.cmake`) fails when a folder under `internal/`, `include/lens/` or `tests/` holds more than 15 source files (`.cpp .hpp .mm .h`, the files of the folder itself, not of its sub-folders) and is neither split nor on
`cmake/structure_exceptions.txt`, where each exception is one line, `<folder> | <the reason>` (today: the folders still to be split, each with its ticket). A line without a reason fails; a line for a folder that is small or gone does no harm. The limit is one constant in the script.
`folder_check_works` tests the check on small trees.

`layers_are_one_way` (`cmake/CheckLayerOrder.cmake`) checks the includes of the modules that have been layered: `cmake/structure_layers.txt` lists each module's layers from the lowest (`inspect: protocol < methods < session transport`), and a file may
include its own layer, its siblings (the layers on one rank) and lower ones, not a higher one (the files directly in the module's folder are above all of them). `layer_check_works` tests that check on small trees. A module is added
to the list when it is layered.

## Acceptance criteria

What "done" means for a ticket is written down as data in `.claude/skills/accept/criteria.json`, and the `accept` skill (`/accept #N`) runs the criteria that apply to the kind of change and prints pass, fail or not-checkable for each with the evidence. A criterion whose tool does not exist yet is **not-checkable**, never a pass. Before it, `/ticket-audit` reviews the files of the ticket (`.claude/skills/ticket-audit/checklist.json`); the whole-engine `audit` stays separate.

To add a criterion, add an entry to `criteria.json`: `id`, `appliesTo` (the kinds of change from `changeKinds`), `why`, `how` (`run`: commands; `read`: what to look at; `note`: when it cannot be checked yet) and `evidence` (what to print). The skill text does not change.
