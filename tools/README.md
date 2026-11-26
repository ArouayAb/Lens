# Tools

Development tools that are not part of the library. How the project is built and tested is not here: it is in `CMakePresets.json` (debug, release,
sanitize), and `mise.toml` has the few tasks you use every day (`mise tasks` lists them).

| Tool | What it does | Run it with |
|---|---|---|
| `instrument_logging.py` | Adds the logging macros of `internal/util/Log.hpp` to functions that have none (reads the code with libclang; it needs the debug build for its compiler flags) | `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`, then `.venv/bin/python tools/instrument_logging.py [files]` |
| `make_textures.py` | Writes the sample textures in `resources/textures` | `python3 tools/make_textures.py` |
| `make_sample_model.py` | Writes the sample glTF model in `resources/models` | `python3 tools/make_sample_model.py` |
| `make_collector_assets.py` | Downloads the CC0 sources and rebuilds Collector's models and textures (needs `curl` and `unzip`) | `python3 tools/make_collector_assets.py` |

Only the first has a dependency (the pinned packages of `requirements.txt`); the others use only Python's standard library. They write files that are
committed, so they are run rarely. Tools that a test needs are not Python: the end-to-end tests are C++ (`tests/e2e`, see `docs/testing.md`).

The golden picture of the end-to-end tests is rewritten with `mise run golden:update`.
