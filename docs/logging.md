# Logging

The engine writes a short log of what happened: the device it chose, the files it loaded, the settings it applied, a swapchain made again, an error it
caught. It is for the people who build Lens, and for finding out afterwards what the engine did. **It exists in Debug builds and in every build that has the inspection server (the profile and sanitize presets); not in the release preset.**

```
2026-11-26 20:04:38.242 [info] [t2832534] Vulkan device "Apple M4 Pro": Vulkan 1.3.357, validation on
2026-11-26 20:04:38.411 [info] [t2832551] Engine 0.2.0 created: Vulkan backend, GPU "Apple M4 Pro", headless
2026-11-26 20:04:38.814 [info] [t2832551] Model loaded: games/collector/assets/models/coin.glb (1 parts)
2026-11-26 20:04:38.823 [info] [t2832551] The game stopped after 3 frames
```

## Writing a log line

```cpp
LENS_LOG(info, "Texture loaded: {}", path);
LENS_LOG(warn, "{}; the settings of the game are used", error.what());
```

`LENS_LOG(level, format, values...)` takes a `std::format` string, which is checked when the code is compiled. When nobody wants that level the call costs
one comparison and its values are not evaluated. In a build without logging the text is still checked against its values, but nothing is compiled.

What deserves a line: something that happens once, or rarely, and that you would want to know about when something is wrong later. A device or a window
being made, a file being read, settings changing, a resource made again, a failure that is turned into a return value. What does not: anything that runs
per frame, per draw or per entity, getters, conversions. (`guarded()` in `util/Errors.hpp` logs every error it catches, as `error`, with the function it
was caught in.)

## A failure is not silent

A call of the public interfaces that fails is told in the log with the reason, so that nobody has to ask `lastError()` to find out: `guarded()` logs every error it catches (a name that is already taken, a file that is missing, a handle of another set of assets), as `error`, with the function. A mistake that is not an error the call can return gets a `warn` of its own: `Scene::setMesh` with a mesh handle that names no mesh (never made, or released) or a material handle that names no material (the thing would not be drawn, silently: a whole scene was built once with default materials and nobody saw it). A call that works says nothing. The inspection tool gets the warnings and errors with the answers (see below).

## Levels

| Level | For |
|---|---|
| `trace` | very frequent things, only while hunting one problem (nothing uses it now) |
| `debug` | detail that is only interesting for one subsystem |
| `info` | what is created, loaded or changed |
| `warn` | something is wrong but the engine goes on (a damaged settings file, a validation message, Vulkan missing) |
| `error` | an error that was caught and turned into a return value |

## Switching it on, off, and choosing where it goes

Environment variables, so no code changes to look at a different level:

| Variable | Meaning | Default |
|---|---|---|
| `LENS_LOG` | the level of the file: `trace`, `debug`, `info`, `warn`, `error`, `off` | `debug` |
| `LENS_LOG_FILE` | the path of the log file; `off` for no file | `lens.log` in the user's log folder (`~/Library/Logs/Lens` on macOS, `$XDG_STATE_HOME/lens` or `~/.local/state/lens` on Linux, `%LOCALAPPDATA%\Lens\logs` on Windows) |
| `LENS_LOG_CONSOLE` | the level of the console (standard error) | `warn`, so the console stays quiet |

The file rotates (8 MB, three files). The tests run with `LENS_LOG=off`.

## The inspection tool reads the warnings

An engine that is inspected (`--inspect PATH`, see `zoom/README.md`) has a **tap** on the log (`Log::setTap`): every `warn` and `error` line, from whatever thread writes it and whatever `LENS_LOG` says about the file and the console, is given to the inspection server, which keeps it in a ring of recent lines (`engine.log`), makes a `log` event of it (`events.read`, and pushed to the connected client; at most 20 a second, a burst of 50: the event that goes through says how many were left out, the lines are all in the ring), and puts it in the `warnings` of the client's next answer. So a failure that is turned into a return value (`guarded()` logs every error it catches) reaches the tool with its reason, and a tool that reads `warnings` after each call cannot miss it. A line is cut at 2,000 characters. See `docs/telemetry.md`.

## Not in release builds

`LENS_LOGGING` (a CMake option) is ON in Debug builds and in builds that have the inspection server (`LENS_INSPECT`: an engine that is inspected tells its warnings and errors to the tool), and OFF in the others (the release preset). When it is off, `LENS_LOG` compiles to nothing, the logging
library (spdlog) is not fetched or compiled, the library contains no trace of it, and the functions of `util/Errors.hpp` have no extra parameter. A release
build can still ask for it with `-DLENS_LOGGING=ON`. Messages the player must see (a missing Vulkan driver, a damaged settings file) are also written to
standard error, which does not depend on this option.
