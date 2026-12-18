# Project notes for Claude

## Project overview

ASGE ("A Simple Game Engine") is a modular, lightweight, cross-platform 2D
game engine written in modern C++ (C++23), built on top of
[SDL3](https://www.libsdl.org/). It focuses on performance (thin
abstractions over SDL, custom allocators, a thread pool), simplicity (small
composable subsystems rather than one monolith), extensibility (an
ECS-based gameplay layer, a signal/event system for decoupled
communication), and tooling (debug logger, timing/profiling, runnable
examples). Target platforms are Windows, Linux and macOS; rendering
currently goes through SDL3, with other backends (OpenGL/Vulkan/DirectX)
only a future possibility.

Development follows a roadmap under `docs/roadmap/` — see
`docs/roadmap/README.md`: its `now/`, `next/`, `later/` and `done/` folders say
what is in flight, what is ready to start (each with a full spec), what is only
an idea and what has shipped. `docs/roadmap/00-overview.md` has the high-level
vision. Check the README for what is current instead of assuming. When you start building a roadmap item or its PR merges, use the
`roadmap-track` skill to keep the folders and the README in step.

### Repository layout

```
src/ASGE/       Engine source (Application, Core, Events, Game, Input, Video)
examples/       Small standalone programs demonstrating each subsystem
tests/          GoogleTest unit test suite
docs/roadmap/   Design docs and the roadmap (now / next / later / done)
scripts/        Dependency-fetching scripts (SDL3, stb) for each platform
third-party/    Vendored dependencies (fetched by the scripts above)
cmake/          CMake package config used when ASGE is installed
```

### Build & test

CMake ≥ 3.31, C++23 compiler. Fetch vendored deps first
(`scripts/install-deps.ps1` / `.sh`), then use the presets in
`CMakePresets.json` (e.g. `cmake --preset windows`, `cmake --build --preset
windows`, `ctest --preset windows-debug`). Full details, plus how to
consume ASGE from another C++ project, are in [README.md](README.md).

## Code documentation

Every function — public API or internal `_internal`/SDL-translation helper —
gets a Doxygen block on its **declaration** (the header, not a repeated one on
an out-of-line `.cpp` definition): a one-line `@brief`, then, only if needed,
a blank ` *` line and at most 3 lines on what a caller must know
(preconditions, lifetime, failure behaviour). If there is nothing to add, stop
at the brief: there is no minimum length. Never describe file formats,
validation rules or how the function works inside. Skip
`@param`/`@return`/`@tparam` breakdowns unless the signature alone doesn't
make them obvious.

```cpp
// Good
/**
 * @brief Loads a quest set: its flags and every quest it lists.
 *
 * Fails with the first error found.
 */

// Bad: restates the file format
/**
 * @brief Loads a <QuestSet> file: its flags and every quest it lists.
 *
 * The root holds at most one <Flags> of <Flag name> and any number of
 * <Quest name path> entries. Flag and quest names must be unique...
 */
```

File-local helpers (anonymous-namespace functions in a `.cpp` that no header
declares) have no declaration to put the block on, so their block stays on the
definition; every other function documents its header declaration only.

Every struct/class data member gets a small trailing `//` comment beside it
(what it holds, a few words); don't Doxygen-block a field.

Do not Doxygen any Component Serializer and internal attributes or methods.

Inline comments for structs/class attributes **MUST BE SMALL**.

**DO NOT OVERCOMMENT OR OVERDOCUMENT THINGS THAT DO NOT NEED!!!!!!!!!!!!!!**

## Commit messages

This repo follows **gitmoji + Conventional Commits**:

```
<type>(<scope>): <emoji> <Short imperative summary, no trailing period>

<Optional body: what changed and why, wrapped like prose. Multi-paragraph
is fine for anything non-trivial — this repo's history favours a real
narrative over a bullet list.>
```

- **type**: `feat`, `fix`, `docs`, `test`, `refactor`, `chore`, `ci`, `build`.
- **scope**: lowercase, the subsystem/folder touched — `filesystem`,
  `strings`, `input`, `ecs`, `rendering`, `roadmap`, `skills`, `workflows`,
  `deps`, `structure`. Omit only for a repo-wide `chore` (e.g. a CHANGELOG
  bump).
- **emoji** follows `type`, not the scope:
  - `feat` → `:sparkles:`
  - `fix` → `:bug:`
  - `docs` → `:memo:` (or `:truck:` if it's purely moving/restructuring docs)
  - `test` → `:white_check_mark:`
  - `refactor` → `:recycle:` for behavior-preserving logic changes,
    `:truck:` for a pure rename/move
  - `ci` → `:construction_worker:`
  - `build(deps)` → `:heavy_plus_sign:` for adding a dependency, `:truck:`
    for renaming/relocating one
- **Summary**: capitalized, imperative ("Add", "Fix", "Implement" — not
  "Added"/"Fixes"), short enough to read in a `git log --oneline`.

Examples from this repo's history:
```
feat(filesystem): :sparkles: Implement Virtual File System
fix(strings): :bug: Make StringCRef a genuine const reference
test(filesystem): :white_check_mark: Add VirtualFileSystem unit test suite
docs(roadmap): :memo: Updates Asset pipeline tasks adding Virtual File System Implementation
refactor(structure): :truck: Renames Core/Allocators Folder into Core/Memory to fit more datastructures inside of it
ci(workflows): :construction_worker: Adds concurrency checks for duplicated workflows
```

Merge commits and automated `chore: update CHANGELOG.md for vX.Y.Z (#N)`
commits are machine-generated and don't follow this pattern — don't imitate
them for a hand-written commit.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
