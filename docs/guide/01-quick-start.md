# 1. Quick start

In this chapter you build Lens, make a small project of your own and see a spinning cube in a window. Then you make it react to the keyboard.
You need about 15 minutes, most of it waiting for the first build.

## What you need

| Tool | Why |
|---|---|
| A C++20 compiler | Apple Clang on macOS (the only platform verified so far) |
| [CMake](https://cmake.org) 3.25 or newer, and [Ninja](https://ninja-build.org) | the build |
| The [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home) | the Vulkan headers and loader, and the `glslc` shader compiler. `glslc` is only needed to *build* Lens: the shaders are compiled into the library |
| [mise](https://mise.jdx.dev) (optional) | short commands for building and testing. Everything it does can also be done with plain `cmake` |

You do not need to install anything else: GLFW, EnTT, Jolt Physics, miniaudio and the rest are downloaded by CMake the first time and compiled into the library.

> **Running a game** needs the Vulkan loader (`libvulkan`) on the machine. The Lens library is linked against it, so a program that uses an *installed*
> Lens fails at start with `Library not loaded: @rpath/libvulkan.1.dylib` unless the loader can be found. Run the SDK's `setup-env.sh` in your shell, or on macOS
> set `export DYLD_LIBRARY_PATH=$HOME/VulkanSDK/<version>/macOS/lib`. (Programs built inside the Lens build folder, like `lens_demo`, already know where it is.)

## Step 1: build and install Lens

```sh
git clone <the Lens repository> lens
cd lens
cmake --preset release
cmake --build --preset release
cmake --install build-release --prefix ~/lens-install
```

`cmake --preset debug` (and `build/`) is the same with debug checks and logging; use it while you are learning, and `release` for speed. With mise,
`mise run build` does the configure and build for you.

`~/lens-install` now contains:

```
lib/liblens.dylib          the library (liblens.so on Linux, lens.dll on Windows)
include/lens/              the public headers
lib/cmake/Lens/            the CMake package: Lens::lens and the helper lens_add_game
```

Want to try Lens before making anything? Run the demo from the build folder: `mise run run` (or `./build/lens_demo`). Click the window, then use `W A S D`, `Q`/`E`
and hold the right mouse button to fly around. Every Lens program understands `--help`.

## Step 2: make a project

A Lens game is four small files in a folder of your own:

```
mygame/
  CMakeLists.txt    how to build it
  lens.json         what the program is: its title and the first scene
  start.json        the first scene: a camera, a light, a cube
  spinner.cpp       the behaviour of the cube
```

**`spinner.cpp`**: the only C++ you write. An *entity* is the behaviour of one thing in the game; the engine calls its hooks.

```cpp
#include <lens/lens.hpp>

class Spinner final : public Lens::Entity {
public:
    // The engine calls this on every Spinner, once per frame.
    void onUpdate() override
    {
        transform().rotation = Lens::Quat::angleAxis(Lens::Angle::radians(static_cast<float>(time())), Lens::Vec3::unitY());
    }
};

LENS_ENTITY(Spinner);   // registers the class under the name "Spinner" so scene files can use it
```

**`start.json`**: the scene. Entities are listed with their parts. `"type"` gives an entity the behaviour of a class.

```json
{
  "entities": [
    { "name": "Camera", "transform": { "position": [0, 1, 4], "rotation": [-14, 0, 0] }, "camera": {} },
    { "name": "Sun",    "light": {} },
    { "name": "Cube",   "mesh": "cube", "material": "checker", "type": "Spinner" }
  ]
}
```

**`lens.json`**: the project file.

```json
{
  "title": "My first Lens game",
  "startupScene": "start.json"
}
```

**`CMakeLists.txt`**:

```cmake
cmake_minimum_required(VERSION 3.25)
project(mygame CXX)
set(CMAKE_CXX_STANDARD 20)

find_package(Lens REQUIRED)
lens_add_game(mygame SOURCES spinner.cpp PROJECT lens.json)   # note: there is no main() anywhere
```

`lens_add_game` makes an executable whose `main` is written for you; it calls `Lens::runApplication`, which does the rest. Notice what you did *not* write:
no window, no graphics setup, no frame loop, no command line parsing.

## Step 3: build and run

```sh
cmake -S mygame -B mygame/build -G Ninja -DCMAKE_PREFIX_PATH=~/lens-install
cmake --build mygame/build
./mygame/build/mygame
```

A window opens with a checkered cube spinning in it (the first scene of this chapter has no `speed` setting, so it turns at one radian a second). Close the window to quit.

Try the options every Lens program has:

```sh
./mygame/build/mygame --help                      # lists the options
./mygame/build/mygame --msaa 4                    # smoother edges
./mygame/build/mygame --devtools                  # overlay (frame times, memory); F3 hides it
./mygame/build/mygame --headless --frames 3 --screenshot cube.png    # no window: draw 3 frames, save a picture, quit
```

## Step 4: make it react

Entities can read settings from the scene file and read the keyboard. Replace `spinner.cpp`:

```cpp
#include <lens/lens.hpp>

class Spinner final : public Lens::Entity {
public:
    // The constructor reads this entity's settings from the scene file; each has a default.
    explicit Spinner(const Lens::Properties& properties)
        : degreesPerSecond_(static_cast<float>(properties.number("speed", 90.0)))
    {
    }

    void onUpdate() override
    {
        // deltaTime() is the time of the last frame, so the cube turns at the same speed on a slow or a fast computer.
        const float step = degreesPerSecond_ * static_cast<float>(deltaTime());
        angle_ += Lens::Angle::degrees(input().isDown(Lens::Key::Space) ? -step : step);
        transform().rotation = Lens::Quat::angleAxis(angle_, Lens::Vec3::unitY());

        if (input().wasPressed(Lens::Key::Escape)) destroy();   // removes this cube
    }

private:
    float degreesPerSecond_;
    Lens::Angle angle_;
};

LENS_ENTITY(Spinner);
```

and give the cube a setting in `start.json`: `{ "name": "Cube", "mesh": "cube", "material": "checker", "type": "Spinner", "speed": 180 }`.
Rebuild and run: the cube turns twice as fast, **Space** turns it the other way, and **Escape** makes it disappear.

(Click the window first so it has the keyboard focus.)

## Where to go from here

You have used the main ideas of Lens:

* a **project file** says what the program is, and a **scene file** says what is in the world;
* an **Entity** class gives things behaviour, and is found by name with `LENS_ENTITY`;
* the **engine** owns `main`, the window and the frame loop.

Next: [Core concepts](02-concepts.md) puts names to all of this, or jump to the [Coin Dash tutorial](14-tutorial-coin-dash.md) to build a whole game.

### If it does not work

| What you see | Try |
|---|---|
| `find_package(Lens)` fails | Pass `-DCMAKE_PREFIX_PATH=<where you installed Lens>` |
| The window stays empty and the console has a warning that Vulkan is not available | With the default `--backend auto`, a missing Vulkan driver falls back to the *null* backend, which draws nothing. Run the SDK's `setup-env.sh`. `--backend vulkan` turns the fallback into an error (`No Vulkan compatible GPU found!`); `engine->backend()` tells which one was chosen |
| `Unknown entity type 'Spinner' (known types: FlyCamera, Orbit, Spin)` | The type name is misspelt, or the file with `LENS_ENTITY(Spinner)` is not in `SOURCES` of `lens_add_game` (in a separate static library the linker drops it) |
| `Library not loaded: @rpath/libvulkan.1.dylib` | The Vulkan loader was not found: see the note in "What you need" |
| Nothing responds to the keyboard | Click the window to focus it |
| Anything else | See [Reference and troubleshooting](15-reference.md#troubleshooting) |
