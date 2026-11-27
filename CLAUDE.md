# Lens

A small game engine in C++20 (Vulkan, with a null backend for tests). Public API in `include/lens/`, everything else in `internal/`. Start with `README.md`.

## Rules for working here

* **Everything stays local.** Do not upload anything to any server, push, or publish. Use only local tools.
* **Propose first, apply after the user agrees.** Commit only when asked (or when the user has said to commit at the end of a phase), in the user's style: a
  lowercase plain sentence, no prefix, then the line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Check `git status` before `git add -A`.
* Say how far the plan is at the end of each step.
* Explain simply: the user is a professional engineer, new to graphics and Vulkan.

## Build and test

```
mise run build                        # configure and build (debug, in build/)
mise run test                         # all tests; mise run test unit | integration | api | e2e | checks
ctest --preset window                 # the tests that open windows (they flash the screen; run them after touching windows or program output)
cmake --workflow --preset release     # optimised, warnings are errors
cmake --workflow --preset sanitize    # AddressSanitizer and UndefinedBehaviorSanitizer
```

All of debug, release and sanitize must pass before a commit. `LENS_FUZZ_ROUNDS=20000 ctest --preset sanitize -R damaged` searches the loaders harder.

## Where to read

* `docs/conventions.md`: coordinate system, math types, **code practices** (read before writing code).
* `docs/testing.md`, `docs/logging.md`, `docs/threading.md`, `docs/assets.md`, `docs/entities.md`, `docs/canvas.md`, `docs/input.md`, `docs/physics.md`, `docs/audio.md`: one area each.
* `docs/roadmap.md`: what is done and what is next. `docs/poc-decisions.md`: why things are the way they are (a history; see its "Superseded since" table).

## Known facts

* One test, `integration: settings applied to a windowed engine...`, fails when the display has no usable monitor mode. It is not a regression.
* Windows and Linux have never been built; Windows is a tracked, low-priority goal.
