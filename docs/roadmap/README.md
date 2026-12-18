# Simple Game Engine Roadmap

The roadmap has three parts: what is being worked on now, a status table of every
system, and the plans for work that cuts across systems. Order and status live
here; individual tasks are tracked outside this repo.

## Current focus

Update this section when the focus changes.

**Now**
- **Quest system**, on its way to a PR: events, actions and conditions from
  reflected types, the quest editor, and value checks by field type. See
  [quest-system-plan.md](quest-system-plan.md).
- **Reflection**: field attributes are done. See
  [reflection-plan.md](reflection-plan.md).

**Next**, in this order
1. **Leaf codec**: one conversion between a leaf type (bool, numbers, string,
   name ids) and a format-neutral value, shared by TOML, XML, the inspector
   and quests. First because everything after it needs it, and it closes the
   quest editor's last gap (name and custom values).
2. **Reflection-driven serialization**: write and read reflected structs by
   walking their fields instead of one hand-written `Serializer<T>` per
   component. Needs the codec, and starts by counting how many components are
   plain data.
3. **Level editor**: carry on with its own
   [roadmap](../level_editor_roadmap/roadmap.md).

**Later**, in this order
1. **Collision broad phase follow-ons**: a spatial grid benchmarked against the
   QuadTree, sizing the QuadTree from the camera, then a dynamic AABB tree. A
   scene gets slower silently as colliders grow, so this goes before features.
   See [Physics Phase 2](phase-2/07.2-physics-system.md).
2. **Pathfinding** (navigation grid and A*) for NPC AI, then **behaviour
   trees**: steps 0 to 6 are the usable minimum. See
   [15.2-ai.md](phase-2/15.2-ai.md).
3. **Sprite pivot and PathFollow velocity profiles**: polish for animation
   and movement.
4. **Profiling tooling**: timing API, benchmark support, hardening. Last,
   because it only pays once there is content worth profiling; see
   [optimization-backlog.md](optimization-backlog.md).

## Systems

Each system is split by **phase**, which is how much of it to build:
[`phase-1/`](phase-1/) is the MVP scope, [`phase-2/`](phase-2/) the follow-ons,
and everything later is in [someday.md](someday.md). A system's file is named
`<system-number>.<phase-number>-<name>.md`. Every file starts with its status and
contains goals, current state, design notes, tasks, deliverables and what is out of
scope.

| # | System | Phase 1 | Phase 2 | Later |
|---|---|---|---|---|
| 1 | Core Engine | [Done](phase-1/01.1-core-engine.md) | | |
| 2 | Rendering Primitives | [Done](phase-1/02.1-rendering-primitives.md) | | |
| 3 | ECS | [Done](phase-1/03.1-entity-component-system.md) | [Not started](phase-2/03.2-entity-component-system.md): archetypes, parallel systems | |
| 4 | Input | [Done](phase-1/04.1-input-system.md) | [Not started](phase-2/04.2-input-system.md): gamepad, remapping | [touch](someday.md#input-touch) |
| 5 | Asset Pipeline | [Done](phase-1/05.1-asset-pipeline.md) | [Partly done](phase-2/05.2-asset-pipeline.md): cache in, async loading open | [live reload](someday.md#asset-pipeline-live-reload) |
| 6 | Scene Management | [Done](phase-1/06.1-scene-management.md) | [Done](phase-2/06.2-scene-management.md): prefabs, additive loading | [world streaming](someday.md#scene-management-world-streaming) |
| 7 | Physics | [Done](phase-1/07.1-physics-system.md) | [Not started](phase-2/07.2-physics-system.md): raycasts, CCD, character controller, broad-phase follow-ons | [soft body, vehicles](someday.md#physics-soft-body-and-vehicles) |
| 8 | Audio | [Done](phase-1/08.1-audio-system.md) | [Not started](phase-2/08.2-audio-system.md): spatial audio, streaming | [DSP, reverb](someday.md#audio-dsp-effects-and-reverb-zones) |
| 9 | UI Framework | [Done](phase-1/09.1-ui-framework.md) | [Partly done](phase-2/09.2-ui-framework.md): retained mode in, widget animation open | [Styling and editor: Done](phase-3/09.3-ui-framework.md) |
| 10 | Rendering System (2D) | [Done](phase-1/10.1-rendering-system.md) | [Gated](phase-2/10.2-rendering-system.md): `SDL_GPU` behind a decision gate | |
| 11 | Scripting & Events | | [Partly done](phase-2/11.2-scripting-and-events.md): event bus in, `Script` component open | [managed scripting](someday.md#scripting-managed-scripting-and-runtime-reload) |
| 12 | Networking | | [Deferred](phase-2/12.2-networking.md): single-player MVP | [prediction](someday.md#networking-prediction-and-interpolation), [servers, rollback](someday.md#networking-dedicated-servers-and-rollback) |
| 13 | Optimization | [Partly done](phase-1/13.1-optimization.md): CPU profiling in | [Not started](phase-2/13.2-optimization.md): GPU profiling, job system | [deep pass](someday.md#optimization-streaming-and-ecs-cache-layout) |
| 14 | Documentation | [Done](phase-1/14.1-documentation.md) | [Not started](phase-2/14.2-documentation.md): tutorials | [full manual](someday.md#documentation-the-full-engine-manual) |
| 15 | AI | | [In progress](phase-2/15.2-ai.md): path following in; pathfinding, behaviour trees open | |

Optimization and Documentation are continuous: keep profiling cheap and doc
comments current as you go, instead of one pass at the end.

## Streams

Work that cuts across the systems above has its own plan:

| Stream | State | Plan |
|---|---|---|
| Quest system | In progress | [quest-system-plan.md](quest-system-plan.md) |
| Reflection and game modules | Attributes done; codec and serialization next | [reflection-plan.md](reflection-plan.md) |
| Level editor | In progress | [level_editor_roadmap/roadmap.md](../level_editor_roadmap/roadmap.md) |

Backlogs that belong to no single system:
- [beyond-the-roadmap.md](beyond-the-roadmap.md): gaps found after the MVP, such as
  save-game persistence and timers.
- [optimization-backlog.md](optimization-backlog.md): known performance costs, none
  measured yet.
- [someday.md](someday.md): later phases nothing needs yet.

The vision and target platforms are in [00-overview.md](00-overview.md). The earlier
tier order (Tier 0 to 4) is in git history; its reasoning survives in the priority
line of each system file that is not done.
