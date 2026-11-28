---
name: audit
description: Run a full technical audit of the Lens code (architecture, code quality, SOLID and patterns, simplicity, build and tooling), then work the findings off in committed phases. Use when the user asks for an audit, a full review, or a refactoring pass over the whole engine. Not for reviewing a single diff (use code-review).
---

# Audit

A full review of Lens, followed by a phased clean-up. The first audit (2026-11-26) is recorded in `docs/poc-decisions.md`, section "Audit and refactoring"; read it first so you do not redo or reverse what was decided, and so you know what was skipped on purpose.

Follow the project rules in `CLAUDE.md`: everything stays local, propose before applying, commit only when asked (or when the user has said to commit at the end of each phase), say how far the plan is at the end of each step, and explain simply (the user is a professional engineer, new to graphics and Vulkan).

## 1. Prepare

1. Read `docs/conventions.md` (code practices), `docs/roadmap.md`, and the audit section of `docs/poc-decisions.md` (including its "Superseded since" table).
2. `git status` must be clean. Work on a branch or worktree, not on `develop`.
3. Record the baseline: run `mise run build` and `mise run test`, and note the test count and any failures. The known failure in `CLAUDE.md` is not a regression.

## 2. Review (read-only, no edits)

Review the code along six axes. Read the code; do not judge from file names or line counts alone.

| Axis | Look for |
|---|---|
| Architecture | Layering between `include/lens/` and `internal/`, dependency direction, hidden global state, ownership and lifetimes, thread rules (`docs/threading.md`) |
| Structure | **Folders are layers.** A module's files are grouped in sub-folders by responsibility; a component may use its own files, its siblings and lower layers, not a higher layer (siblings using each other is fine: do not propose contortions to avoid it); no folder over about 15 files unless listed with a reason in `cmake/structure_exceptions.txt`; the test tree mirrors the source tree; names do not do the work of a folder. This holds for the public headers (`include/lens/`) and the tests too. Count the files of every folder first (`ls`) |
| Code quality | Duplicated tables, switches and constants; magic numbers; long functions; dead code; error handling; comments that describe the past |
| SOLID and patterns | Classes with several reasons to change, concrete dependencies that should be an interface (and are hard to test), state machines with no test |
| Simplicity | Machinery that does not pay for itself (generated code, tracing, per-function logging, unused options); what could be deleted |
| Build and tooling | Presets, CMake structure, scripts, CI, dependencies, how long a developer waits |

Also run the sanitizer build first (`cmake --workflow --preset sanitize`). In the first audit it found three real memory bugs before any reading did. If time allows, damage the loaders with `LENS_FUZZ_ROUNDS=20000 ctest --preset sanitize -R damaged`.

Record each finding as: what, where (`file:line`), why it matters, the fix, and its size. Mark whether it is a bug, a risk, or a tidy-up.

## 3. Propose

Present the findings to the user, grouped into phases, most valuable and least risky first:

1. Bugs and safety (sanitizers, memory errors, real defects). Always first.
2. Tooling and build.
3. Duplication and one-table-per-fact clean-ups.
4. Structure of the code (folders as layers, splitting large classes, inverting dependencies, making logic testable). A folder move is its own phase, mechanical and alone in its commit, so that the history shows only moves (every user of a moved path is updated in the same step).
5. Anything larger, as separate items the user can drop.

For each choice with a real alternative, state the alternative and why you would not take it. Also list what you propose to **skip on purpose** and why (a change that adds a class to remove two variables, a behaviour change for little gain). Wait for the user to agree on the list and the order before editing anything.

## 4. Work the phases

For each agreed phase:

1. Make the change. Add or extend tests with it; a bug found by a refactor gets a test that fails without the fix (break the code once on purpose to confirm).
2. Run all three builds: debug (`mise run build`, `mise run test`), release (`cmake --workflow --preset release`) and sanitize (`cmake --workflow --preset sanitize`). All must pass.
3. If the change touches windows, the swapchain, or what programs print, run `ctest --preset window`. These tests are not in the default run, and the first audit shipped one regression that only they caught.
4. Check `git status`, then commit (when asked or agreed): a lowercase plain sentence, no prefix, then the `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>` line.
5. Say how far the plan is.

If a phase turns up something the plan did not expect, stop and tell the user rather than widening the phase.

## 5. Record

When the phases are done:

1. Add an "Audit and refactoring (date)" section to `docs/poc-decisions.md`: what was reviewed, what was decided and why, the alternatives rejected, what was skipped on purpose, the test count before and after, and any regression you caused and what caught it.
2. Add rows to its "Superseded since" table for every earlier entry that is no longer true. Entries are history; do not edit old ones.
3. Update `docs/roadmap.md` and any other doc whose description changed.
4. Nothing is pushed or published. Tell the user the branch and the commits.

## Principles carried from the first audit

- Sanitizers first; they find bugs that review does not.
- A fact lives in one place (one table, one constant, one version string).
- Make logic testable by putting a small interface between it and the system it drives (window, renderer); this finds bugs in the logic.
- Prefer deleting machinery over tuning it.
- Do not add API versioning, caching or deferred-destruction schemes without a measurement or a failing case that asks for them.
