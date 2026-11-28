# Tools

Development tools that are not part of the library. How the project is built and tested is not here: it is in `CMakePresets.json` (debug, release,
sanitize), and `mise.toml` has the few tasks you use every day (`mise tasks` lists them).

| Tool | What it does | Run it with |
|---|---|---|
| `make_textures.py` | Writes the sample textures in `resources/textures` | `python3 tools/make_textures.py` |
| `make_sample_model.py` | Writes the sample glTF model in `resources/models` | `python3 tools/make_sample_model.py` |
| `lens_profile_compare` | Compares two saved profiles (`--profile-out`) and fails when a gated number rose too much; a C++ program, built with the rest (`build/lens_profile_compare`). See `docs/profiling.md` | `lens_profile_compare BASELINE CURRENT` |
| `lens_texcompress` | Writes a compressed copy (ASTC blocks, KTX2) next to every picture in the files or folders given, which the engine then loads instead of the picture; needs a release build (`build-release/lens_texcompress`). See `docs/assets.md` | `lens_texcompress games/bench/assets` |
| `make_collector_assets.py` | Downloads the CC0 sources and rebuilds Collector's models and textures (needs `curl` and `unzip`) | `python3 tools/make_collector_assets.py` |

The Python ones use only Python's standard library and write files that are committed, so they are run rarely. Tools that a test needs are not Python: the
end-to-end tests are C++ (`tests/e2e`, see `docs/testing.md`).

The golden picture of the end-to-end tests is rewritten with `mise run golden:update`.
