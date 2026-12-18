# Documentation — Phase 1


*See [README](../README.md). Other phases:
[Phase 2](../later/tutorials.md) (beginner tutorials),
[Phase 3](../later/someday.md#documentation-the-full-engine-manual) (full engine manual).*

## Goals
A place for docs to live, and the habit of keeping them current — not a
comprehensive reference yet.

## Current state
This roadmap itself (`docs/roadmap/`) is the documentation that currently exists,
plus inline doc comments on public headers (see `CLAUDE.md`'s doc-comment
guideline: every function gets a short comment on its declaration). There's no
generated API reference or docs site yet.

## Design notes
- **Same shape as [13-Optimization](../later/profiling.md): continuous, not a
  terminal step.** Keep doc comments and this roadmap current as code changes,
  rather than deferring all documentation to a single pass at the end — that pass
  tends to never actually happen, or happens against stale code.
- **"Setup docs site" means picking a generator that can consume the doc comments
  already being written** (e.g. Doxygen), not authoring new prose from scratch —
  the raw material is already accumulating per `CLAUDE.md`'s guideline.

## Tasks
- [x] Pick and configure a docs-site generator that consumes existing doc comments
- [x] Publish the generated reference somewhere reachable (even just a build
      artifact/local output, to start)
- [x] Keep this roadmap's per-system docs current as each system's actual state
      changes — already the working pattern established across every phase file
      in this directory

## Deliverables
- A generated API reference from existing doc comments, even if minimal
- This roadmap continuing to reflect actual code state as it's extended

## Explicitly out of scope for Phase 1
Beginner tutorials ([Phase 2](../later/tutorials.md)); a full engine
manual ([Phase 3](../later/someday.md#documentation-the-full-engine-manual)) — both need more finished
systems to document than currently exist.
