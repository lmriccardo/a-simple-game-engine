---
name: roadmap-track
description: Keep docs/roadmap and the root README in step with the work. Use when starting to build a feature that has a roadmap doc (move it to now/), when opening or finishing a PR for it (watch the PR, then move it to done/ once it merges), or when asked to "track", "start" or "close out" a roadmap item.
---

The roadmap folders are the status: `next/` ready, `now/` in flight, `done/` shipped.
`scripts/roadmap.py` does the mechanical part (move with `git mv`, rewrite links,
regenerate the Now/Next/Done lists in `docs/roadmap/README.md`, the status lines in the
root README, and the docsite list). Never edit those generated blocks by hand.

Always confirm `git branch --show-current` first; docs commits go on the feature
branch, never `main`.

## 1. Start

When implementation of a roadmap item begins (an explicit "implement", or its branch is
created) and the item has a doc in `next/` or `later/`:

1. Make sure you are on the feature branch.
2. `python scripts/roadmap.py start <slug>` (slug = filename without the `NN-` prefix).
   A `later/` doc with no full spec: write the spec to the `next/` template first
   (see the roadmap README), then start it.
3. Commit only the roadmap files, not the user's other changes:
   `git add docs/roadmap README.md docsite && git commit -- docs/roadmap README.md docsite`
   with `docs(roadmap): :memo: Start <title>` (repo commit style, with the trailer).
4. No roadmap doc exists for the work? Say so; do not invent one unasked.

While building, tick the doc's `## Tasks` checkboxes as each task lands, in the same
commit as the code. Update the doc if the design changed.

## 2. Open the PR

Before opening it, decide whether the work is big enough for an engine **minor**: a new
system, a refactor, a breaking change, or a behavioural change in the engine. Small
features and fixes are patches. The script cannot judge size, so you do: read the
roadmap doc and the diff, state your reasoning in one line, and ask the user when it is
borderline. Then run `python scripts/version.py check`, adding `--minor` for a minor.
An editor-only change, however big, never bumps the engine; it only moves the editor
number. Put the proposal in the PR body, e.g.
`Version: engine 0.10.2 -> 0.10.3, editor 2.0 -> 2.1 (applied at release)`. Never edit those generated blocks by hand.

Always confirm `git branch --show-current` first; docs commits go on the feature
branch, never `main`.

## 1. Start

When implementation of a roadmap item begins (an explicit "implement", or its branch is
created) and the item has a doc in `next/` or `later/`:

1. Make sure you are on the feature branch.
2. `python scripts/roadmap.py start <slug>` (slug = filename without the `NN-` prefix).
   A `later/` doc with no full spec: write the spec to the `next/` template first
   (see the roadmap README), then start it.
3. Commit only the roadmap files, not the user's other changes:
   `git add docs/roadmap README.md docsite && git commit -- docs/roadmap README.md docsite`
   with `docs(roadmap): :memo: Start <title>` (repo commit style, with the trailer).
4. No roadmap doc exists for the work? Say so; do not invent one unasked.

While building, tick the doc's `## Tasks` checkboxes as each task lands, in the same
commit as the code. Update the doc if the design changed.

## 2. Open the PR

Before opening it, decide whether the work is big enough for a **minor**: a new system,
a refactor, a breaking change, or a behavioural change in the engine. Small features and fixes are patches. The script cannot judge size, so you do: read the
roadmap doc and the diff, state your reasoning in one line, and ask the user when it is
borderline. Then run `python scripts/version.py check`, adding `--minor` for a minor
. An editor-only change, however big, never bumps the engine: it only moves the
editor number. Put its proposal in the PR body, e.g.
`Version: engine 0.10.2 -> 0.10.3, editor 2.0 -> 2.1 (applied at release)`. Never edit
`CMakeLists.txt` in the feature PR: versions are bumped at release, not per PR.

Open the PR only when the user asks (it is outward-facing). The PR body links the
roadmap doc and carries the version proposal. Then start the background watch, which re-invokes you when it exits:

```bash
# run with run_in_background: true
until s=$(gh pr view <N> --json state -q .state) && [ "$s" != OPEN ]; do sleep 120; done; echo "$s"
```

Tell the user the watch is running and that it only lives as long as this session; if
the session ends, `/roadmap-track done <slug>` finishes the job by hand.

## 3. After the watch exits

- **CLOSED** (not merged): report it. Leave the doc in `now/`.
- **MERGED**: `main` is protected, so the move goes through a small docs PR:
  1. `git switch main && git pull`, then `git switch -c docs/roadmap-done-<slug>`.
  2. `python scripts/roadmap.py done <slug>`.
  3. Trim the doc to what shipped and where it lives in the code (keep it short), and
     update the `README.md` status lines if the feature deserves a ✅ bullet.
  4. `python scripts/roadmap.py check`, commit as
     `docs(roadmap): :truck: Move <title> to done`, push, open the PR.
  5. Report the PR link. Never merge it yourself.

Never force-push, and never work on the stale `docs/gh-pages-site` branch.

## 4. Release

Only when the user says "release": on a clean, up-to-date `main`, run
`python scripts/version.py apply` (same `--minor` choice), commit `CMakeLists.txt` as
`build(versioning): :bookmark: version <engine>e<editor>`, and stop. Pushing the commit
and the `v<engine>e<editor>` tag is the user's call: the tag triggers the release workflow.
