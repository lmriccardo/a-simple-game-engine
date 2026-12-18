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
- **Quest system**, on its way to a PR: events, actions and conditions from reflected
  types, the quest editor, value checks by field type.
  [now/quest-system.md](now/quest-system.md)
- **Reflection**: field attributes are done; the rest moved to Next.
  [now/reflection.md](now/reflection.md)

## Next, in this order
1. [Leaf codec](next/01-leaf-codec.md): one conversion between a leaf type and a
   format-neutral value, shared by TOML, XML, the inspector and quests.
2. [Reflection-driven serialization](next/02-reflection-driven-serialization.md):
   serialize plain-data components by walking their reflected fields.
3. [Level editor](next/03-level-editor.md): carry on with its
   [own roadmap](../level_editor_roadmap/roadmap.md).

## Later
Roughly in the order to promote them. Each is an initiative, not a system.

- [Physics follow-ons](later/physics-follow-ons.md): spatial grid and dynamic AABB tree
  broad phase, raycasts, CCD, character controller. The broad phase goes first: scenes
  slow down silently as colliders grow.
- [AI](later/ai.md): pathfinding (navigation grid, A*) and behaviour trees; steps 0 to 6
  of the tree plan are the usable minimum.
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
[Core engine](done/core-engine.md),
[rendering primitives](done/rendering-primitives.md),
[ECS](done/entity-component-system.md), [input](done/input-system.md),
[asset pipeline](done/asset-pipeline.md), [scene management](done/scene-management.md),
[physics](done/physics-system.md), [audio](done/audio-system.md),
[UI framework](done/ui-framework.md), [2D rendering system](done/rendering-system.md),
[documentation](done/documentation.md),
[prefabs and additive scenes](done/prefabs-and-additive-scenes.md),
[UI styling](done/ui-styling.md).

## How a doc moves
`later/` to `next/` when it gets a full spec. `next/` to `now/` when its branch opens.
`now/` to `done/` when it merges, trimmed to what shipped and where it lives in the
code. Move it with `git mv`, then update its line in this file: moving is the status
change, so docs carry no status line of their own.

Every `next/` doc follows one template: Goal and why it is next; Depends on; Design;
Tasks (a checklist, each with a rough size); Tests; Risks and open questions; Out of
scope; Done when.
