# Simple Game Engine Roadmap

Where a doc lives says where the work stands. Vision and target platforms are in
[00-overview.md](00-overview.md).

| Folder | Meaning |
|---|---|
| [`now/`](now/) | In flight: has a branch. Keep it to one to three docs. |
| [`next/`](next/) | Ready to start, in order (`01-`, `02-`, ...). Each has a full spec. |
| [`later/`](later/) | Ideas and unstarted work, with the design notes gathered so far. |
| [`done/`](done/) | Shipped. Kept as the record of what was built and why. |

## Now
<!-- roadmap:now -->
- [Quest Management System](now/quest-system.md): Events, actions and conditions from reflected types, the quest editor, and value checks by field type.
- [Reflection and game modules](now/reflection.md): Quest events from reflected types loaded from a game DLL; field attributes are done.
<!-- /roadmap:now -->

## Next, in this order
<!-- roadmap:next -->
1. [Leaf codec](next/01-leaf-codec.md): One place that knows how a leaf type (bool, integers, floats, string, name ids) turns into a format-neutral value and back.
2. [Reflection-driven serialization](next/02-reflection-driven-serialization.md): Write and read reflected structs by walking their fields, so a plain-data component needs no hand-written `Serializer<T>`.
3. [Level editor](next/03-level-editor.md): Carry on with the editor's own phased roadmap.
<!-- /roadmap:next -->

## Later
Roughly in the order to promote them. Each is an initiative, not a system.

- [Physics follow-ons](later/physics-follow-ons.md): spatial grid and dynamic AABB tree
  broad phase, raycasts, CCD, character controller. The broad phase goes first: scenes
  slow down silently as colliders grow.
- [Pathfinding](later/pathfinding.md): a navigation grid, A*, smoothing, dynamic
  obstacles and steering; steps 0 to 4 are the usable minimum. A navmesh is the last step.
- [Behaviour trees](later/behaviour-trees.md): the decision layer for NPCs; steps 0 to 6
  are the usable minimum.
- [Retained UI and animation](later/retained-ui-and-animation.md): widget animation
  (retained-mode widgets are in).
- [Scripting and events](later/scripting-and-events.md): the `Script` component (the
  event bus is in).
- [Async asset loading](later/async-asset-loading.md)
- [Gamepad and remapping](later/gamepad-and-remapping.md)
- [Spatial audio](later/spatial-audio.md)
- [Profiling](later/profiling.md) and [GPU profiling and jobs](later/gpu-profiling-and-jobs.md):
  only pay off once there is content worth profiling.
- [ECS storage and parallelism](later/ecs-storage-and-parallelism.md)
- [GPU rendering](later/gpu-rendering.md): behind a decision gate.
- [Networking](later/networking.md): deferred, single-player MVP.
- [Tutorials](later/tutorials.md)

Backlogs: [someday.md](later/someday.md) (touch, live reload, streaming, soft body,
managed scripting, rollback, full manual), [beyond-the-roadmap.md](later/beyond-the-roadmap.md)
(gaps found after the MVP) and [optimization-backlog.md](later/optimization-backlog.md)
(known costs, none measured yet).

## Done
<!-- roadmap:done -->
- [Asset Pipeline](done/asset-pipeline.md)
- [Audio System](done/audio-system.md)
- [Core Engine](done/core-engine.md)
- [Documentation](done/documentation.md)
- [ECS (Entity Component System)](done/entity-component-system.md)
- [Input System](done/input-system.md)
- [Physics System](done/physics-system.md)
- [Prefabs and additive scenes](done/prefabs-and-additive-scenes.md)
- [Rendering Primitives](done/rendering-primitives.md)
- [Rendering System (2D)](done/rendering-system.md)
- [Scene Management](done/scene-management.md)
- [UI Framework](done/ui-framework.md)
- [UI Styling and States](done/ui-styling.md)
<!-- /roadmap:done -->

## How a doc moves
`later/` to `next/` when it gets a full spec. `next/` to `now/` when its branch opens.
`now/` to `done/` when it merges, trimmed to what shipped and where it lives in the
code. Moving is the status change, so docs carry no status line of their own.
`scripts/roadmap.py start|done <slug>` does the move, rewrites links and regenerates
the Now, Next and Done lists here and the status lines in the root README; the
`roadmap-track` skill runs it. Only Later is edited by hand.

Every `next/` doc follows one template: Goal and why it is next; Depends on; Design;
Tasks (a checklist, each with a rough size); Tests; Risks and open questions; Out of
scope; Done when.
