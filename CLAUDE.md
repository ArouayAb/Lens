# Lens

A small game engine in C++20 (Vulkan, with a null backend for tests). Public API in `include/lens/`, everything else in `internal/`. Start with `README.md`.

## Rules for working here

* **Local by default; GitHub for the backlogs.** The code stays local: commit only when asked, and push only when asked. With the user's **personal** Claude account (this one) the GitHub repo `ArouayAb/Lens` (private) is used for **issues and the Project board** (the backlogs: engine, game, tooling, examples; see `docs/direction.md`), through `gh`. The rule of staying fully local, with no plugins or connectors pushed to or read from, is for the user's **professional** account: if the session is not the personal one, do not use GitHub. Never upload assets, tokens or machine details.
* **Propose first, apply after the user agrees.** Commit only when asked (or when the user has said to commit at the end of a phase), in the user's style: a
  lowercase plain sentence, no prefix, then the line `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Check `git status` before `git add -A`.
* **Tickets are the documentation for designs and specs** (GitHub issues: an epic for the whole, child tickets in full with acceptance criteria), not markdown files; a ticket is Ready only when its design is validated and its decisions are Accepted (the Decisions view of the Lens project). See `docs/direction.md`.
* **Keep the board up to date, always:** when starting a ticket, move it to In progress first (and say so in a comment if useful); when the work is done and awaiting the owner, move it to In review; when accepted, Done and closed; when blocked, add `status:blocked` and note why. Update the board in the same step as the work, not after.
* **Run `/ticket-audit` before a ticket moves to In review:** it reviews only the files the ticket changed (the `audit` skill stays the project-wide review), fixes what is small, makes a ticket for the rest, and posts the result as a comment on the ticket.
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

All of debug, release and sanitize must pass before a commit. `LENS_FUZZ_ROUNDS=20000 ctest --preset sanitize -R damaged` searches the loaders harder.

## Where to read

* `docs/conventions.md`: coordinate system, math types, **code practices** (read before writing code).
* `docs/testing.md`, `docs/logging.md`, `docs/threading.md`, `docs/assets.md`, `docs/entities.md`, `docs/canvas.md`, `docs/input.md`, `docs/physics.md`, `docs/audio.md`: one area each.
* `docs/roadmap.md`: what is done and what is next. `docs/poc-decisions.md`: why things are the way they are (a history; see its "Superseded since" table).

## Known facts

* The benchmark: `lens_bench` is in `games/bench`, its plan and findings in `docs/benchmark.md`, the work after it in `docs/roadmap.md` (phases 21 to 25).
* One test, `integration: settings applied to a windowed engine...`, fails when the display has no usable monitor mode. It is not a regression.
* **Platform focus (decided 2026-11-28): macOS only** (Apple silicon, Vulkan through MoltenVK). Linux is expected to be easy later and Windows to need work; neither is built or tested, and nothing is done for them now. **Priority: a stable, resilient, well-maintained engine first, features after** (see `docs/direction.md`).
