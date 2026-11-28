# Direction

Where Lens is going and how the work is done. Read at the start of a step. Decisions made are logged at the end with the date and the reason, so the direction can be picked up from here without being told again.

## The product
A small game engine in C++20 that aims at photorealistic scenes at a speed and a memory the machine can hold, built so that one person (and an AI agent working with them) can understand, change and trust all of it.

## The platform
**macOS on Apple silicon only** (Vulkan through MoltenVK; the null backend for tests). Linux later (expected to be easy), Windows after that (expected to need work). Nothing is done for them now: no code, no CI, no docs beyond a mention.

## The order
1. **A stable, resilient, well-maintained engine.** Tests that mean something, loaders that survive damaged files, failures that are loud, tools that show what the engine is doing.
2. **Then features,** in the order of the roadmap (surface depth, the vertex stage, skeletal animation, foliage and wind, air and light).
Features do not start while the stability work has open items that the user has called blocking.

## The user
The developer-owner: a professional engineer, new to graphics and Vulkan, who sets the vision and reviews direction, not every step. The tools and docs are for the AI agent doing most of the work as much as for them: the agent cannot see motion, cannot click around, and loses detail over long sessions, so the engine should be inspectable, scriptable and checked by tools.

## How the work goes (the autonomy ladder)
- **Decide and go:** reversible and local choices (file layout, names, tuning numbers, tests, internal structure). Write it in the decision log if it was a real choice.
- **Decide, flag it:** public API, file formats, dependencies, the shape of a protocol. Record it, and say it in the report; the user can overturn it.
- **Ask first:** anything irreversible, costly or outward-facing (publishing, deleting data, spending money, changing the platform scope). Never commit unless told to.
- As choices are confirmed by the user, the kinds they confirm move down the ladder. Reviews get rarer, not skipped: each phase ends with a short report with evidence (numbers, captures), not only "tests pass".

## The backlogs (GitHub, decided 2026-11-28)
Work is tracked as **GitHub issues in `ArouayAb/Lens`** (private), in four backlogs told apart by the label `backlog:engine`, `backlog:game`, `backlog:tooling`, `backlog:examples`, on **one GitHub Project, "Lens"** (https://github.com/users/ArouayAb/projects/2) with a board view for each backlog (Engine, Game, Tooling, Examples), each filtering on its label (`label:"backlog:engine"` and so on), and an "All" table. Columns: Backlog, Ready, In progress, In review, Done; fields Backlog, Priority, Kind, Autonomy. Every ticket has exactly one `backlog:*` label (that is its tag). The work already done and committed (from `git log`) is in the project as closed tickets, labelled `status:done`. The roadmap's phases are now epics and tickets there; `docs/roadmap.md` keeps the history and the reasoning.
- **A ticket is ready** (`status:ready`) when it has: context (where it came from), scope and out of scope, **acceptance criteria as a checklist that a test, a measurement or a capture can settle**, a test tier (`tier:area`, `tier:dependents`, `tier:full`), an autonomy level (`autonomy:go|flag|ask`), an area label (`area:*`, the same names the `check` command uses to pick tests), a type and a priority (`priority:p0` blocks the direction, p1 important, p2 useful, p3 someday).
- **Refinement is just in time:** epics hold the plan; their child tickets are written when the epic is about to start, with what was learned by then.
- **Pick work** from `status:ready`, highest priority first, stability before features. Reference the ticket in commits (`#12`) and tick its acceptance items with the evidence (numbers, captures, test names) when done; the acceptance skill does this check.
- Issue forms for the four backlogs are in `.github/ISSUE_TEMPLATE/` (they take effect on GitHub once pushed).

## Quality bar
A change is done when: it builds and its tests pass in the debug, release and sanitize presets; the tests that target the changed area pass at every step and the full matrix at a release; the docs that describe it are updated; a bug fixed has a test that fails without the fix; and, for anything visual or temporal, it was checked by a tool and not only by a still picture.

## Decisions
- 2026-11-28: macOS only; stability and tooling before features (roadmap, phase T).
- 2026-11-28: backlogs on GitHub issues and a Project (four backlogs), replacing phases as the way work is tracked; the personal Claude account may use GitHub, the professional one stays local.
