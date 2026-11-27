# 3. Projects, building and the command line

This chapter is about everything around your code: the project file, the CMake helper, the options every Lens program understands, how settings from different
places combine, writing your own `main` if you want to, and what to ship.

## The project file: `lens.json`

`lens.json` is the one place that says what the program *is*. Every key is optional, and **a key that does not exist is an error**, so a typo is never silently ignored.

```json
{
  "title": "My game",
  "startupScene": "scenes/start.json",
  "settingsFile": "my_game.json",
  "window": { "resizable": true },
  "device": { "backend": "auto", "validation": true },
  "settings": {
    "graphics": { "msaa": 4, "shadows": "high" },
    "developer": { "enabled": false }
  }
}
```

| Key | Meaning |
|---|---|
| `title` | The window title, and the base of the settings file name. Default: `Lens`. |
| `startupScene` | The scene file loaded at start, **relative to the project file**. Without it the world starts empty (a `Game` can build it in `onStart`). |
| `settingsFile` | The name of the player's settings file in the user's settings folder. Default: made from the title (`"My first Lens game"` becomes `my_first_lens_game_settings.json`). |
| `window.resizable` | Whether the player can resize the window. Default: true. |
| `device.backend` | `"auto"` (best available), `"vulkan"` or `"null"` (draws nothing). |
| `device.validation` | Extra error checking in the graphics API (debug builds). Default: true. |
| `settings` | The game's **default settings**, in the format of a settings file (see [chapter 12](12-settings.md#the-settings-file)). |

`//` comments are allowed in `lens.json` and in scene files.

### Where the project file is found

The engine looks, in this order, for:

1. the file named by `--project FILE` (an error if it does not exist);
2. `lens.json` in the folder of the executable;
3. `lens.json` in the current folder;
4. the file given to `lens_add_game(... PROJECT ...)`, whose place is built into the program as a default, so a development build finds it from any folder.

A program with no project file at all still runs (an empty world, the defaults), which is handy for a game that builds everything in code.
For a game you ship, put `lens.json` next to the executable.

### Paths

The paths in `lens.json` and in scene files are **relative to the file that contains them**. Paths your own code opens (for example `assets().loadTexture("wood.png", ...)`) are
ordinary paths, relative to the current folder unless you make them absolute. Use `GameInfo::projectDirectory` (given to `Game::onStart`) to build paths next to your project file:

```cpp
void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override
{
    const std::string wood = std::string(info.projectDirectory) + "/textures/wood.png";
    wood_ = engine.assets().loadMaterial(wood.c_str());
}
```

## CMake: `lens_add_game`

After `find_package(Lens REQUIRED)`, there are two ways to make a program:

```cmake
# 1. The engine runs the program: you write entities (and perhaps one Game), the engine writes main().
lens_add_game(mygame
    SOURCES player.cpp coin.cpp mygame.cpp
    PROJECT lens.json            # optional: the default project file for development
    LIBRARIES mylib)             # optional: more libraries to link

# 2. You write main() yourself and link the library.
add_executable(tool main.cpp)
target_link_libraries(tool PRIVATE Lens::lens)
```

**The files with `LENS_ENTITY` and `LENS_GAME` must be sources of the program itself** (or of an `OBJECT` library). If they were in a *static* library, the linker would drop
their object files, because nothing refers to them, and the registration would go with them. Symptom: `Unknown entity type 'Coin'`. Fixes:

```cmake
add_library(gamecode OBJECT coin.cpp player.cpp)                   # an OBJECT library: its objects are always linked
target_link_libraries(gamecode PUBLIC Lens::lens)
lens_add_game(mygame SOURCES main_entry.cpp LIBRARIES gamecode)

# or keep a static library and force it in:
target_link_libraries(mygame PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,gamecode>")
```

`LIBRARIES` is fine for code that your sources call *directly* (as Collector does with its rules and its `game` library). Collector is the model for a larger game:
`games/collector/CMakeLists.txt` keeps its plain logic in a library that does not depend on Lens at all, which makes it easy to test.

Your code is built with whatever compiler flags you choose. Lens' headers need **C++20** (designated initializers, `<compare>`), so set `CMAKE_CXX_STANDARD 20`.

## The options of every Lens program

Every program run by the engine understands these. Run any of them with `--help`.

| Option | What it does |
|---|---|
| `--project FILE` | use this project file |
| `--headless` | no window: the game runs without input until `--frames` is reached (or something calls `requestQuit`) |
| `--backend auto\|vulkan\|null` | choose the graphics backend; `null` draws nothing (good for tests and servers) |
| `--frames N` | stop after N frames |
| `--settings FILE` | use this settings file instead of the player's usual one |
| `--msaa N` | anti-aliasing: 1, 2, 4 or 8 samples (limited to what the GPU supports) |
| `--devtools` | turn on the developer tools: overlay, list of controls (see [chapter 13](13-debugging-and-testing.md)) |
| `--screenshot FILE` | save the last frame as a PNG when the program is done (needs the Vulkan backend) |
| `--profile-out DIR` | record every frame with the profiler and save `frames.csv`, `trace.json` and `summary.json` into DIR when done (see chapter 13) |
| `--profile-frames N` | with `--profile-out`: stop after N recorded frames |
| `--profile-warmup N` | with `--profile-out`: do not record the first N frames |
| `--fixed-time S` | make `time()` constant, so every run draws the same picture |
| `--help`, `-h` | print the options (the options of your `Game` follow, if it has any) |

The exit code is 0 after a normal run, 1 if something failed (a bad scene file, no graphics device), and 2 for a wrong command line.

### Options of your own

A `Game` can add options. The engine hands it anything it does not know:

```cpp
class MyGame final : public Lens::Game {
public:
    // "--seed 7": arguments[0] is "--seed", arguments[1] is "7". Return how many are yours; 0 means "not mine", which the engine reports as an error.
    size_t onOption(const char* const* arguments, size_t count) override
    {
        if (std::string(arguments[0]) == "--seed" && count >= 2) { seed_ = std::atoi(arguments[1]); return 2; }
        return 0;
    }
    const char* usage() const override { return "  --seed N            the level to play\n"; }   // shown by --help
private:
    int seed_{1};
};
LENS_GAME(MyGame);
```

## How settings from different places combine

A Lens game has settings (window size, vsync, MSAA, volumes, ...; see [chapter 12](12-settings.md)). They come from four places, each on top of the one before:

1. **built-in defaults** (`EngineSettings{}`);
2. **the game's defaults**: the `"settings"` key of `lens.json`;
3. **the player's settings file** in the user's settings folder, which the engine reads at start and which the player's choices are saved into;
4. **the command line** (`--msaa 4`, `--devtools`).

The player's settings folder is `~/Library/Application Support/Lens` on macOS, `$XDG_CONFIG_HOME/lens` (or `~/.config/lens`) on Linux and `%APPDATA%\Lens` on Windows.
**A `--headless` run neither reads nor writes the player's settings** unless you name a file with `--settings`, so tests and screenshots are not influenced by what a player once chose.
When a settings file is read, the program prints `Loaded settings from <path>`.

## Writing your own `main`

You rarely need to, but the library is the same either way. This is the whole engine in a few lines:

```cpp
#include <lens/lens.hpp>
#include <cstdio>

int main()
{
    try {
        Lens::EngineConfig config;
        config.window.title = "My game";
        config.settings.graphics.msaa = 4;
        auto engine = Lens::Engine::create(config);          // throws Lens::Error if there is no window or no usable graphics device

        Lens::Scene& scene = engine->scene();
        Lens::EntityRef camera = scene.create("Camera").setCamera({});
        camera.transform().position = {0, 1, 4};
        camera.transform().rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(-14), Lens::Vec3::unitX());
        scene.setActiveCamera(camera);                        // from code a camera must be made the active one (a scene file does it for you)
        scene.create("Sun").setLight({});
        scene.create("Cube").setMesh(engine->assets().cube(), engine->assets().checkerMaterial());

        engine->run([](Lens::Engine& engine, double dt) {   // optional: called every frame, after the entities, before drawing
            (void)engine; (void)dt;
        });
        return 0;
    } catch (const Lens::Error& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
```

* `Engine::create` returns a `Lens::Ptr<Engine>`, which destroys the engine through the library when it goes out of scope. Everything you got from the engine becomes invalid then.
* `EngineConfig` is grouped by concern: `headless`, `window`, `device`, `clock`, `audio`, `settings` and `settingsFile`. Every field has a default, so `Engine::create({})` works.
  Strings you put in it must outlive the engine.
* **`engine->run()`** loops `beginFrame()` and `endFrame()` until the window closes. You can write the loop yourself:

  ```cpp
  while (engine->beginFrame()) {      // events, time, entities' hooks; false when it is time to stop
      // ... your per-frame code ...
      engine->endFrame();             // draws and shows the frame
  }
  ```
* The settings file is **not** read automatically in your own `main` unless you set `config.settingsFile`. (`runApplication` does that for you, from the project file.)
* Entity classes registered with `LENS_ENTITY` are known to every engine in the program, so scene files with `"type"` work here too. `engine->registerEntity<T>("Name")` makes a type known
  to *one* engine only.
* You can still call `Lens::runApplication(argc, argv)` from your own `main` to get everything of the first sections (a generated `main` is only this one line).

When is your own `main` the right choice? When you embed Lens in a larger application, run several engines (tests do), or need to control start-up in ways the project file does not
allow. For a game, prefer `lens_add_game`.

## Headless and offscreen use

An engine with `config.headless = true` (or `--headless`) has no window, takes no input and runs as fast as it can. Combined with the Vulkan backend it can still *draw*:

```cpp
Lens::EngineConfig config;
config.headless = true;
config.clock.fixed = true;                    // every run is identical
config.clock.fixedTime = 2.0;                 // time() is 2.0 seconds
auto engine = Lens::Engine::create(config);
engine->scene().loadFile("level.json");
(void)engine->beginFrame();                   // one frame: entities run at the fixed time
engine->renderToFile({1280, 720}, "level.png");
```

`renderToImage(size, rgba, capacity)` gives you the pixels (`width * height * 4` bytes, sRGB) instead. With `Backend::Null` nothing is drawn, but scenes, entities, physics,
audio (without a device) and assets all work: that is what tests of game logic use (see [chapter 13](13-debugging-and-testing.md#testing-your-game)).

## Build types

| Preset | Use |
|---|---|
| `debug` (build folder `build/`) | development: checks that crash on wrong-thread calls, graphics validation layers, the log file |
| `release` (`build-release/`) | optimised, warnings are errors, no logging |
| `sanitize` (`build-sanitize/`) | AddressSanitizer and UndefinedBehaviorSanitizer, for hunting memory errors |

These are presets of Lens' own build. For your game use whatever you normally use (`-DCMAKE_BUILD_TYPE=Release`); the Lens library you link is the one you installed.
Debug and release builds of the library behave the same, except for the extra checks and the log (see [chapter 13](13-debugging-and-testing.md#logging)).

## Shipping a game

A game that ships needs, next to each other:

```
mygame                  your executable
liblens.dylib           the Lens library (liblens.so / lens.dll)
lens.json               the project file
scenes/, textures/ ...  your files, at the paths the project and scenes use
```

and, on the player's machine, the **Vulkan loader** (`libvulkan`) with a driver (on macOS, MoltenVK). The library does not carry the loader with it yet; that is a known limit on the
[roadmap](../roadmap.md). Remember the library's font licence, installed to `share/lens/licenses/RobotoMono-OFL.txt`: it has to travel with the library.

Installed library files and the CMake package are produced by `cmake --install <build folder> --prefix <dir>`.
