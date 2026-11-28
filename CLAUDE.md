# Lens

A small game engine in C++20 (Vulkan, with a null backend for tests). Public API in `include/lens/`, everything else in `internal/`. Start with `README.md`.

## Rules for working here

* **Local by default; GitHub for the backlogs.** The code stays local: commit only when asked, and push only when asked. With the user's **personal** Claude account (this one) the GitHub repo `ArouayAb/Lens` (private) is used for **issues and the Project board** (the backlogs: engine, game, tooling, examples; see `docs/direction.md`), through `gh`. The rule of staying fully local, with no plugins or connectors pushed to or read from, is for the user's **professional** account: if the session is not the personal one, do not use GitHub. Never upload assets, tokens or machine details.
* **Propose first, apply after the user agrees.** Commit only when asked (or when the user has said to commit at the end of a phase), in the user's style: a
  lowercase plain sentence, no prefix, then the line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Check `git status` before `git add -A`.
* **Tickets are the documentation for designs and specs** (GitHub issues: an epic for the whole, child tickets in full with acceptance criteria), not markdown files; a ticket is Ready only when its design is validated and its decisions are Accepted (the Decisions view of the Lens project). See `docs/direction.md`.
* **Keep the board up to date, always:** when starting a ticket, move it to In progress first (and say so in a comment if useful); when the work is done and awaiting the owner, move it to In review; when accepted, Done and closed; when blocked, add `status:blocked` and note why. Update the board in the same step as the work, not after.
* **Follow the audit rules while working; the skills are only the safety net.** When a ticket starts, read `docs/conventions.md` and `.claude/skills/ticket-audit/checklist.json` (and the criteria that will apply in `.claude/skills/accept/criteria.json`), and write the code to them from the first line: no bare numbers, one helper instead of two copies, short functions, files in the folder of their layer, limits on every outside input, the edges tested as the tests are written, the docs that the change makes false fixed in the same step. A finding from `/ticket-audit` or `/accept` means a rule was not followed while working: fix it, and say which rule it was so it is followed next time.
* **Do not run the test matrix while working: run it once, at the end.** Running every preset again after each change wastes most of the time. The order is: (1) write the code and its tests to the rules; build only what you need, and run at most the one narrow test (a single binary with a filter, for example `build/zoom/zoom_unit_tests -sf="*capture*"`) when you cannot go on without an answer; (2) when the change is finished, run `/ticket-audit` (it reads; it does not run the presets) and fix what it finds without re-running the suite; (3) run `/accept`, which is the one place the full matrix runs (debug, release, sanitize, tsan and profile as the ticket needs, the fuzz, the window tests when they apply); (4) fix what that run found and re-run only the presets and tests that the fix touches, once. A fix after the matrix does not send you back to the start.
* **Run both skills on every ticket before it moves to In review, by invoking them with the Skill tool, not by writing the report by hand:** first `/ticket-audit` (it reviews only the files the ticket changed; the `audit` skill stays the project-wide review): read `checklist.json` and answer every question, fix what is small, make a ticket for the rest, and post the result as a comment on the ticket. Then `/accept`: run the criteria that apply to the ticket and post the table (pass, fail or not-checkable, with evidence) on it. One audit and one acceptance table for each ticket: a combined or summarised report for several tickets does not count. Small tickets and tickets that only move files are included.
* **Folders are layers (decision #179, clarified by the owner on 2026-11-28):** group files into sub-folders by responsibility, about 15 files at most in a folder (a folder over that is split, or listed with its reason in `cmake/structure_exceptions.txt`). A component may use its siblings and lower layers, not a higher layer: do not contort the code to avoid a sibling include. The public headers and tests are layered too (a path change is fine: the games are refactored). The big flat modules are being split (epic #180).
* Write every ticket or decision number with a short description next to it (`#171 (method table)`).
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

All of debug, release and sanitize must pass before a commit (the run in `/accept` counts, as long as nothing but a fix of its findings changed after it). `LENS_FUZZ_ROUNDS=20000 ctest --preset sanitize -R damaged` searches the loaders harder.

## Zoom: looking into a running game

Use it for a bug that depends on time or on a sequence of frames (the lights that appear and disappear, #16), or to check that a change leaves a repeatable run unchanged. It is the module `zoom/` (read `zoom/README.md`); the server is inside every build except `release`, and is off unless the program is started with `--inspect PATH`. If the MCP server `zoom` is registered (`claude mcp add zoom -- node <repo>/zoom/client/src/mcp/main.ts`), its tools are available; otherwise use `mise run zoom -- ...`.

The usual order: **launch** the program (`zoom_launch`, or `mise run zoom -- launch -- ./build/games/collector/lens_collector`), **fix the clock** (`session.setClock {fixedDelta: 1/60}`) so the run repeats, **step** an exact number of frames (`session.step {frames}`), **read** (`session.state`, `session.hash`), then **quit** (`session.quit`, or `zoom_close`, which also ends a program it launched). Facts to keep in mind:
* `--inspect-wait` holds the program at frame 0, **before anything is drawn**: a window is blank until it is stepped or run. For a game you want to watch, use `--inspect` alone and `session.pause`.
* `session.hash` covers entities (name, parent, Transform) and physics bodies (velocity, counts), **not** components, assets, particles, sound, the GPU or a game's own state. The same level and the same steps give the same hash (Collector, level 1, 300 frames of 1/60 s: `46f3a862b323b0b9`).
* **Modes:** `session.setInspectMode {mode}` chooses how much the inspector does (Armed: only answers; Watch: cheap topics and the frame thumbnail; Deep: per-object records for a short window), and `session.state` and `hello` say the mode and the modes the engine has. **The telemetry core exists (#174, `docs/telemetry.md`), and the profiler's scopes (#175) and the statistics (#176) are topics (level Armed), but no topic needs Watch or Deep yet (first records #8), so Lens still lists only Armed**; Watch and Deep appear when a topic of a higher level is registered, and until then they are refused with the list. Off is a build without the server. The cost of Armed is measured, not promised: it is not measurable above the noise (decision #162).
* A game's own `--seed` chooses its level; `session.setSeed` is a separate value that only a game that asks for it reads.
* **Seeing it:** `capture.frame {width, height, region?}` returns a PNG (an image in the MCP tools, a file with `--out` on the command line); `measure.region {rect, stat, channel, space}` and `measure.pixel {x, y}` measure what a capture shows (luma and the other numbers, as light by default); `measure.frame` is the engine's own numbers. A capture **renders the scene as it is now** (the way `--screenshot` does), not the window's own pixels, and needs a GPU backend: on `--backend null` these answer `unsupported`. The same state gives the same bytes.
* The engine's methods are the only ones today (a game cannot register its own yet). The contact sheet (`capture.sheet`) and the telemetry topics (#8) are not built.
* Sockets are private files (mode 0600) such as `/tmp/zoom-<pid>-<n>.sock`; a leftover from a crash is replaced the next time. Check for stray programs with `pgrep -fl lens_` after a session.

## Where to read

* `docs/conventions.md`: coordinate system, math types, **code practices** (read before writing code).
* `docs/testing.md`, `docs/logging.md`, `docs/threading.md`, `docs/assets.md`, `docs/entities.md`, `docs/canvas.md`, `docs/input.md`, `docs/physics.md`, `docs/audio.md`: one area each.
* `docs/roadmap.md`: what is done and what is next. `docs/poc-decisions.md`: why things are the way they are (a history; see its "Superseded since" table).

## Known facts

* The benchmark: `lens_bench` is in `games/bench`, its plan and findings in `docs/benchmark.md`, the work after it in `docs/roadmap.md` (phases 21 to 25).
* One test, `integration: settings applied to a windowed engine...`, fails when the display has no usable monitor mode. It is not a regression.
* **The games are testbeds (decided 2026-11-28):** Collector, the benchmark, the examples and the stress program exist to exercise the engine, so the engine's contracts (public headers, macros, file formats, settings) may be changed freely when the design asks for it. Update every user of a changed contract in the same step (games, examples, tests, docs) and leave no compatibility shims or aliases kept only for them; a ticket that says a name "stays" for games can be read as "may be renamed" (whether it should is a design question, not a duty). Say the break in the ticket's "As built".
* **Platform focus (decided 2026-11-28): macOS only** (Apple silicon, Vulkan through MoltenVK). Linux is expected to be easy later and Windows to need work; neither is built or tested, and nothing is done for them now. **Priority: a stable, resilient, well-maintained engine first, features after** (see `docs/direction.md`).
