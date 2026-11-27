# Logging

The engine writes a short log of what happened: the device it chose, the files it loaded, the settings it applied, a swapchain made again, an error it
caught. It is for the people who build Lens, and for finding out afterwards what the engine did. **It exists in Debug builds only.**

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

## Not in release builds

`LENS_LOGGING` (a CMake option) is ON in Debug builds and OFF in every other build type. When it is off, `LENS_LOG` compiles to nothing, the logging
library (spdlog) is not fetched or compiled, the library contains no trace of it, and the functions of `util/Errors.hpp` have no extra parameter. A release
build can still ask for it with `-DLENS_LOGGING=ON`. Messages the player must see (a missing Vulkan driver, a damaged settings file) are also written to
standard error, which does not depend on this option.
