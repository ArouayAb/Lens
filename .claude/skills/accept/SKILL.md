---
name: accept
description: Check a finished ticket against the acceptance criteria that apply to its kind of change and report pass, fail or not-checkable for each, with the evidence. Use when a ticket is done and awaiting the owner (`/accept #N`), or when the owner asks if a ticket is really finished. It proposes a verdict; the owner decides.
---

# Accept

'Looks good' has no number attached. This skill turns "is the ticket done" into a table with evidence. **It reports and proposes. It never moves a ticket to Done and never closes it: the owner accepts.**

Follow `CLAUDE.md`: code stays local, commit only when asked, say how far the plan is at the end of each step, explain simply, and write every ticket number with a short description.

## 1. Read the ticket

1. Take the number from the argument, or the ticket that is In progress or In review on the board.
2. `gh issue view N`: the acceptance checkboxes, the labels (`type:*`, `area:*`), the decisions it depends on, its "As built" section, its comments.
3. Find what changed: `git status --short`, `git diff --stat`, and `git log --name-only` for the commits since the ticket moved to In progress.

## 2. Pick the criteria

Read `criteria.json` next to this file. Decide which **change kinds** apply, using the `changeKinds` descriptions (always, bugfix, protocol, loading, window, threads, api, performance, visual, dependency), and say which and why in one line. Take every criterion whose `appliesTo` has one of them. Do not invent criteria in this file's text, and do not drop one because it is inconvenient: if one does not apply, say `not applicable` and why.

## 3. Run each criterion

For each criterion, do its `how`: run the commands under `run`, or read what `read` says. Keep the output. Record one status:

* **pass**: the check was done and met; the evidence is the line or number that shows it.
* **fail**: it was done and not met; the evidence is what was found.
* **not-checkable**: it could not be done, because the tool does not exist yet (the `note` field says so) or the monitor is off. Say what is missing. **Never turn a not-checkable into a pass.**

**This is the one full run of the tests for the ticket.** Run the slow commands once and reuse the output for the criteria that share it. Run the sanitizer and the tests first: they find real defects before reading does. If a criterion fails, fix it and re-run only what the fix touches, once; do not start the whole matrix again.

## 4. Report

Print a table: `id | status | evidence`. Then the proposal, in this order:

1. The count: N pass, N fail, N not-checkable.
2. Each fail, with what to change.
3. Each not-checkable, with what is needed to check it, and whether the owner must look themselves.
4. The acceptance checkboxes of the ticket that are shown and can be ticked, and the ones that cannot.
5. One line: "ready for your acceptance" (no fail, and every not-checkable is something only the owner can judge) or "not ready" with the reason.

Post the table as a comment on the ticket (the ticket is the documentation), headed `Acceptance check (date)`. Do not tick boxes or change the board column yourself except what the work rules already say (In review when the work is done).

## 5. Keep the criteria true

When the owner overrules a verdict, or a defect got through that no criterion would have caught, add or fix the entry in `criteria.json` and say so. Add by adding an entry (`id`, `appliesTo`, `why`, `how`, `evidence`), and by adding a change kind only if no existing one fits. Lens Zoom will read the same file, so keep `how` to commands (`run`) and plain instructions (`read`, `note`).
