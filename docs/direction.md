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

## Tickets are the documentation (decided 2026-11-28)
Designs, specifications and acceptance criteria live in **GitHub tickets** (an epic holds the shape of the whole; child tickets hold each piece in full), not in markdown files, so they can be tracked, split, validated and accepted. Markdown stays for what a user of the engine reads (`docs/guide`, API and subsystem docs that describe what exists) and for history (`docs/poc-decisions.md`); a design is never written as a markdown file first.

## The backlogs (GitHub, decided 2026-11-28)
Work is tracked as **GitHub issues in `ArouayAb/Lens`** (private), in four backlogs told apart by the label `backlog:engine`, `backlog:game`, `backlog:tooling`, `backlog:examples`, on **one GitHub Project, "Lens"** (https://github.com/users/ArouayAb/projects/2) with a board view for each backlog (Engine, Game, Tooling, Examples, Decisions), each filtering on its label (`label:"backlog:engine"` and so on), and an "All" table. Columns: Backlog, Ready, In progress, In review, Done; fields Backlog, Priority, Kind, Autonomy. Every ticket has exactly one `backlog:*` label (that is its tag). The work already done and committed (from `git log`) is in the project as closed tickets, labelled `status:done`. The roadmap's phases are now epics and tickets there; `docs/roadmap.md` keeps the history and the reasoning.
- **A ticket is ready** (`status:ready`) when it has: context (where it came from), scope and out of scope, **acceptance criteria as a checklist that a test, a measurement or a capture can settle**, a test tier (`tier:area`, `tier:dependents`, `tier:full`), an autonomy level (`autonomy:go|flag|ask`), an area label (`area:*`, the same names the `check` command uses to pick tests), a type and a priority (`priority:p0` blocks the direction, p1 important, p2 useful, p3 someday).
- **Refinement is just in time:** epics hold the plan; their child tickets are written when the epic is about to start, with what was learned by then.
- **The board is always current:** starting a ticket moves it to In progress at once, finishing it to In review (the owner accepts and it goes to Done), blocking it adds `status:blocked` with the reason; nothing is done on a ticket that is not In progress.
- **Pick work** from `status:ready`, highest priority first, stability before features. Reference the ticket in commits (`#12`) and tick its acceptance items with the evidence (numbers, captures, test names) when done; the acceptance skill does this check.
- Issue forms for the four backlogs are in `.github/ISSUE_TEMPLATE/` (they take effect on GitHub once pushed).

## Decisions (GitHub, decided 2026-11-28)
Open and made decisions are tickets in the same **Lens** project, tagged `backlog:decisions` and shown in the **Decisions** view (a fifth board view next to Engine, Game, Tooling and Examples): one issue per decision (label `decision`) with the question, the options, a recommendation and the consequences. The field **Decision** holds Proposed, Under discussion, Accepted, Rejected or Superseded (shown on every card); the board column (Status) follows it: Proposed is Backlog, Under discussion is In review, and Accepted, Rejected and Superseded are Done. A decision is closed with the answer and the date written in it, and one line is added to the log below. A ticket that depends on a decision is not ready until the decision is Accepted.

## Quality bar
A change is done when: it builds and its tests pass in the debug, release and sanitize presets; the tests that target the changed area pass at every step and the full matrix at a release; the docs that describe it are updated; a bug fixed has a test that fails without the fix; and, for anything visual or temporal, it was checked by a tool and not only by a still picture.

## Decisions
- 2026-11-28: macOS only; stability and tooling before features (roadmap, phase T).
- 2026-11-28: backlogs on GitHub issues and a Project (four backlogs), replacing phases as the way work is tracked; the personal Claude account may use GitHub, the professional one stays local.
- 2026-11-28: inspection protocol transport (#153): JSON-RPC 2.0, one JSON object per line, over a Unix socket.
- 2026-11-28: inspection protocol binary data (#154): base64 in the JSON for v0, behind a framing and blob abstraction so a binary side channel can be added later without changing handlers.
- 2026-11-28: inspection protocol roles (#155): one controller, many read-only observers.
- 2026-11-28: inspection protocol stability (#160): documented and versioned, experimental until 1.0.
- 2026-11-28: telemetry (#156): one subsystem for spans, metrics and records (profiler, statistics and trace points are views and sinks of it), gated at run time; epic #173.
- 2026-11-28: MCP adapter language (#159): TypeScript with the MCP SDK; it is the first part of Lens Zoom, the one external tool that is expected to replace the Python scripts in tools/.
- 2026-11-28: reading back a frame in a windowed run (#158): internal first, used only by Zoom's adapter; a public Engine::captureFrame when a game needs it.
- 2026-11-28: how overhead is judged (#162): a method, not fixed budgets (work counts, own scopes, paired A/B with an A/A noise floor, scaling against the cost class, fraction of the frame, regression against its own history, memory caps); first data point: the idle Zoom server is not measurable above the noise (+0.72 us +/- 1.76 per frame of 102 us).
- 2026-11-28: the frame thumbnail (#161): on in Watch mode, off in Armed.
- 2026-11-28: structure (#179): folders are layers (no folder over about 15 files, one-way includes, tests mirror sources, a check with a shrinking allow-list); the whole code base is moved in mechanical steps (epic #180); new code is layered from now on.
- 2026-11-28: structure clarified by the owner (#179, #188): the dependency rule is light (a component may use its siblings and lower layers, not a higher one); the public headers and the API tests are layered too, their paths change and every user is updated with no forwarding headers (the engine is 0.x); the 15-file limit stays, with exceptions listed with a reason.
- 2026-11-28: the games are testbeds: the engine's contracts may change freely, every user (games, examples, tests, docs) is updated in the same step, and no compatibility aliases are kept for them (owner).
