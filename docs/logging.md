# Logging

Every function of `internal/` logs when it starts, with its arguments, and when it ends, with its result. This is for the people who build Lens
(and for finding out what the engine did): **it exists in Debug builds only**.

```
2026-11-25 17:11:56.220 [info]  > EngineImpl::EngineImpl(config=<Lens::EngineConfig>)
2026-11-25 17:11:56.220 [debug]   > AssetsImpl::addTexture(image=1x1, colorSpace=0, name="", options=<Lens::TextureOptions>)
2026-11-25 17:11:56.220 [debug]   < AssetsImpl::addTexture -> #2
2026-11-25 17:11:56.220 [trace]   > Renderer::drawFrame(scene=0x1013a0, overlay=null, debugLines=null)
```

`>` is a start, `<` an end, and the lines are indented by how deep the calls are. Numbers, texts, pointers, the math types, handles and sizes are shown;
other values are named by their type, or by their number of items.

## Levels

| Level | What logs at it |
|---|---|
| `trace` | what runs every frame or every draw: the renderer's frame, the command lists, input, the clock, the statistics, the scene's accessors, the entity types that come with the engine. Very many lines |
| `debug` | everything else |
| `info` | what is created and destroyed once: the engine, the device, the window, the swapchain and targets, the assets, loading a scene, a model or settings |

Caught errors (functions that turn an exception into a return value, see `util/Errors.hpp`) are logged as `error`, with the name of the function.

## Switching it on, off, and choosing where it goes

Environment variables, so no code changes to look at a different level:

| Variable | Meaning | Default |
|---|---|---|
| `LENS_LOG` | the level of the file: `trace`, `debug`, `info`, `warn`, `error`, `off` | `debug` |
| `LENS_LOG_FILE` | the path of the log file; `off` for no file | `lens.log` in the user's log folder (`~/Library/Logs/Lens` on macOS, `$XDG_STATE_HOME/lens` or `~/.local/state/lens` on Linux, `%LOCALAPPDATA%\Lens\logs` on Windows) |
| `LENS_LOG_CONSOLE` | the level of the console (standard error) | `warn`, so the console stays quiet |

The file rotates (8 MB, three files). When no sink wants a level, the call costs one comparison: nothing is formatted. The tests run with `LENS_LOG=off`.

## Not in release builds

`LENS_LOGGING` (a CMake option) is ON in Debug builds and OFF in every other build type. When it is off:

* the macros of `util/Log.hpp` expand to nothing and their arguments are never evaluated,
* `LENS_RETURN(level, name, value)` is a plain `return value;`,
* the logging library (spdlog) is not fetched or compiled, and the library contains no trace of it (`nm` finds no `Log::` and no `spdlog` symbol),
* the functions of `util/Errors.hpp` have no extra parameter.

A release build can still ask for it with `-DLENS_LOGGING=ON`.

## What a function looks like

```cpp
void Foo::bar(int count, const std::string& name)
{
    LENS_LOG_BEGIN(debug, "Foo::bar", count, name);
    ...
    LENS_LOG_END(debug, "Foo::bar");                       // the last statement of a function without a result
}

int Foo::size() const
{
    LENS_LOG_BEGIN(trace, "Foo::size");
    LENS_RETURN(trace, "Foo::size", items_.size());        // works the result out, logs it, then returns it
}
```

The end is the last thing a function does: nothing runs after the log except the `return` of a value that already exists. (One exception: a function that returns
a type that can be neither copied nor moved, such as `makePool` in `VulkanDevice.cpp`, logs its end without the result and then returns the new object.)

### A trap: do not give `LENS_RETURN` an expression that returns a reference to a temporary

`LENS_RETURN` keeps the result as `auto&& result = (expression)`, so that a function returning a reference still does. If the expression is a call that
returns a reference to one of its arguments and an argument is a temporary, such as `std::clamp(x, 0.0f, 1.0f)`, `std::min(a, 1)` or
`std::max(f(), 0)`, the temporary is gone at the end of that declaration and the macro then logs and returns a dangling reference. Only Debug builds are
affected (without logging the macro is a plain `return`), and it usually still "works", so only the sanitizer build finds it
(`cmake --workflow --preset sanitize`). Put the value in a local first: `const int height = std::clamp(...); LENS_RETURN(..., height);`.

## Adding logging to new code

`tools/instrument_logging.py` adds the macros to every function that does not have them yet (it reads the code with libclang; the instructions are at its top).
It needs the debug build (for `compile_commands.json`) and a `.venv` with the pinned libclang:

```
python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt
.venv/bin/python tools/instrument_logging.py                                   # all of internal/
.venv/bin/python tools/instrument_logging.py internal/engine/NewThing.cpp      # or only some files
```

It skips what cannot or should not log: `constexpr` functions, functions with a deduced return type, lambdas, getters of one statement in headers, functions whose
returns are written by a macro, and the logging itself. Which level a function gets is decided in the table at the top of the script.

## Not done

The logging has no tests of its own (decided when it was added). Where the log file lives is an environment variable and not a field of `EngineSettings`; making it a setting would
change the public API.
