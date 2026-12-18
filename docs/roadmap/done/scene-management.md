# Scene Management — Phase 1


*See [README](../README.md). Other phases:
[Phase 2](prefabs-and-additive-scenes.md) (prefabs, additive loading),
[Phase 3](../later/someday.md#scene-management-world-streaming) (world streaming).*

## Goals
Assemble [03-ECS](entity-component-system.md) entities and
[05-Asset Pipeline](asset-pipeline.md) asset references into something bigger
than one hand-written `IGame` per example — a scene that can be loaded and saved.

## Current state
Done. `SceneSerializer::Save`/`Load` round-trip a `Registry`'s entities through a
TOML file (`[[entity]]` array-of-tables, one subtable per component, each named after
its `Serializer<T>::kTableName`); `SceneManager` builds on that with `LoadScene`/
`UnloadScene`/`SaveScene` plus `RequestLoad`/`RequestUnload` + `ApplyPendingTransition`
for swapping scenes mid-frame safely. `examples/scene_demo` spawns its whole entity
set from `assets/scene.toml` instead of code, the way `ecs_demo::SpawnEntities` used to
be the only option.

## Design notes
- **This phase is what actually defines ECS serialization**, not the other way
  around. [03-ECS Phase 1](entity-component-system.md) deliberately built no
  serialization/reflection layer, noting scene management would drive the real
  requirements (which components, in what format) once it exists — that's this doc.
  Guessing at a generic reflection system before this phase would have been
  premature; this phase is where that guess gets replaced with an actual answer.
- **Depends on [05-Asset Pipeline Phase 1](asset-pipeline.md)'s
  asset-handle concept** — a scene needs to reference assets (which texture a
  `Sprite` uses) by something more durable than a hardcoded path per demo.
- **Load/save, not a generic serialization framework.** Scoped to "can a scene's
  entities+components round-trip to a file and back", not a reflection system that
  serializes arbitrary C++ types.

## Tasks
- [x] Define what a "scene" is: a set of entities + their components + asset
      references, in some concrete file format (TOML is already parsed by
      [01-Core Engine](core-engine.md)'s config system — reusing that parser
      over inventing a new format is the obvious first thing to try)
- [x] Scene load: file → populated `Registry` ([03-ECS](entity-component-system.md))
- [x] Scene save: populated `Registry` → file
- [x] Feed the concrete serialization requirements this uncovers back into
      [03-ECS Phase 2](../later/ecs-storage-and-parallelism.md) — turned out small
      enough to land directly here instead: `Registry::AllEntities()` (enumerate every
      entity regardless of components, needed to walk a scene for saving) was added to
      Phase 1's `Registry`, not deferred. No reflection was needed either — a closed
      compile-time list (`components::SerializableComponents`) of `Serializer<T>`
      specializations was enough, so Phase 2 ECS's archetypes/parallel-scheduling scope
      is unaffected.

## Deliverables
- A scene file format (even a minimal one) that at least one example's entity set
  can round-trip through — `examples/scene_demo`
- Load/save API taking/producing a `Registry` — `SceneSerializer`, `SceneManager`

## Explicitly out of scope for Phase 1
Prefabs and additive loading ([Phase 2](prefabs-and-additive-scenes.md)), world
streaming ([Phase 3](../later/someday.md#scene-management-world-streaming)).
