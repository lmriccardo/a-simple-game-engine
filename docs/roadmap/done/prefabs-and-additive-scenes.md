# Scene Management — Phase 2
<!-- name: Prefabs and additive scenes -->


*See [README](../README.md). Other phases:
[Phase 1](scene-management.md) (load/save),
[Phase 3](../later/someday.md#scene-management-world-streaming) (world streaming).*

## Goals
Reusable entity templates (prefabs), and loading more than one scene at a time
(additive loading — e.g. a persistent HUD scene layered over a level scene).

## Design notes
- **Prefabs are a template over [Phase 1](scene-management.md)'s scene
  format** — the same entity+component+asset-reference shape, rather than a separate
  concept. A prefab is one root entity plus its children, saved with
  `SceneSerializer::SavePrefab`, cached as an asset by `AssetManager::GetScenePrefab`
  and spawned with `SceneSerializer::Instantiate`. Instances are independent copies,
  and the only per-instance override is the root `Transform`.
- **Additive loading** keeps one *primary* scene plus a set of *additive* scenes live
  in the shared `Registry`. Switching the primary with `LoadScene` suspends the outgoing
  one into an in-memory snapshot, but additive scenes (`LoadSceneAdditive` /
  `UnloadAdditiveScene`, or the queued `RequestLoadAdditive` / `RequestUnloadAdditive`)
  stay live, so `Game`'s whole-registry systems update and draw them with no extra
  plumbing. `ActiveEntities()`, `SaveScene()` and `CreateEntity()` still mean "primary
  only". `LoadScene` of an additive scene fails with `SceneError::SceneLoadedAdditively`,
  and `Hierarchy` links across scenes are unsupported.

## Tasks
- [x] Prefab format + instantiation (spawn N copies of a template, each with its own
      `EntityId`)
- [x] Additive scene loading (load a second scene's entities into the same
      `Registry` without unloading the first)

## Deliverables
- At least one example using a prefab to spawn multiple similar entities
- At least two scenes loaded additively at once

## Explicitly out of scope
World streaming — see [Phase 3](../later/someday.md#scene-management-world-streaming).
