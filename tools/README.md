# Tools

Development tools that are not part of the library. How the project is built and tested is not here: it is in `CMakePresets.json` (debug, release,
window, coverage, ci), and `mise.toml` has one short task for each thing you do (`mise tasks` lists them).

| Tool | What it does | Run it with |
|---|---|---|
| `instrument_logging.py` | Adds the logging macros of `internal/util/Log.hpp` to functions that have none (reads the code with libclang) | `mise run instrument` (all of `internal/`) or `mise run instrument -- internal/engine/NewThing.cpp` |
| `make_textures.py` | Writes the sample textures in `resources/textures` | `mise run assets:textures` |
| `make_sample_model.py` | Writes the sample glTF model in `resources/models` | `mise run assets:model` |
| `make_collector_assets.py` | Downloads the CC0 sources and rebuilds Collector's models and textures (needs `curl` and `unzip`) | `mise run assets:collector` |

The only tool with a dependency is the first: `mise run tools:setup` makes `.venv` and installs the pinned packages of `requirements.txt` (the other
tools use only Python's standard library). Tools that a test needs are not Python: the end-to-end tests are C++ (`tests/e2e`, see `docs/testing.md`).

Coverage is a CMake target: `mise run test:coverage`. The golden picture of the end-to-end tests is rewritten with `mise run golden:update`.
