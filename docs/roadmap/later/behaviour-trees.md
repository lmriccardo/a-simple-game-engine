# Behaviour trees

*Priority: Tier 3 — worth doing once there are NPCs to drive. Not MVP (no
`phase-1` doc: an MVP game can move NPCs with plain system code). See
[README](../README.md). Design notes: `docs/theory/Behaviour Tree Roadmap for
ASGE.pdf`. Related: [Pathfinding](../now/pathfinding.md) (the movement a tree leaf requests),
[Physics follow-ons](physics-follow-ons.md) (ray casts),
[Scripting & Events](scripting-and-events.md) (the event bus a perception
system can publish on).*

## Goals
The deciding part of non-player behaviour: a behaviour tree (BT), a shared,
data-driven tree that each agent ticks to pick its current action. Moving along
a route is [pathfinding](../now/pathfinding.md)'s job; a tree only asks for it.

## Current state
**There is no decision layer yet.** Movement along an authored route exists
(`Path`, `PathFollow`, `PathFollowingSystem`; see [pathfinding](../now/pathfinding.md)),
and that is all an NPC can do without game-specific system code.

## Design notes
- **A BT is a policy, not a plan.** Every node returns `Success`, `Failure` or
  `Running`; composites (`Sequence`, `Selector`, `Parallel`) pick the next child,
  decorators modify one child's result, and leaves are the only place game logic
  lives. Priority comes from child order, not from explicit transitions.
- **Engine vs. game boundary.** The engine owns the runtime: node semantics,
  blackboard, tree asset and system. The game owns the leaves (`CanSeeEnemy`,
  `Attack`) and registers them by name, so the engine holds no game types.
- **Definition vs. instance.** A tree is an immutable shared asset; per-entity
  state (active child indices, blackboard) lives in a component. One definition
  ticks many agents.
- **Flat node array with index links**, leaves as plain function pointers, not a
  `unique_ptr` graph or virtual dispatch in the tick path.
- **Memory and reactive composites both exist**, as a per-node flag. Preemption
  must abort the running path so leaves can stop movement and release resources:
  most real BT bugs are lifecycle bugs.
- **Data travels through a blackboard**, never through the tree. A perception
  system writes it; conditions only read it. Actions leave requests (a movement
  target, an animation) for the systems that already own them, such as
  `PathFollowingSystem`.
- **Trees are authored as XML** (one file, several named trees, `{key}` blackboard
  references, `<SubTree ID/>` reuse). XML is for tree assets only; scenes and
  config stay TOML. The parser is an open decision: vendor a small one or write
  a minimal one that reports line numbers.
- **Out of the tree**: state-like behaviour ("stay in mode X until Y") and
  multi-step planning fit an outer FSM, a utility layer or a planner around it.

## Tasks
Each step ends in something testable and is built only on proven pieces. A usable minimum is steps 0 to 6.
- [ ] 0. Settle the design decisions above (engine/game boundary, representation,
      parser, memory vs. reactive)
- [ ] 1. Core tick semantics with no ECS: `Status`, `Sequence`, `Selector` over a
      hard-coded tree
- [ ] 2. Node lifecycle and abort: enter/tick/exit, reactive variants, a running
      action aborted exactly once when preempted
- [ ] 3. Decorators, added as concrete trees need them: Inverter, Succeeder,
      Repeat, Retry, Cooldown, Timeout
- [ ] 4. Blackboard: fixed-capacity typed store, keys interned to integer ids at
      load, `Result<T>` access
- [ ] 5. Split definition from instance: 1,000 agents of one tree tick
      independently
- [ ] 6. ECS integration: a `BehaviorTree` component and `BehaviorTreeSystem`,
      leaves receiving `Registry&` and `Entity`, respecting `Disable`
- [ ] 7. Data-driven trees: XML schema, leaf registry, load-time validation that
      names the file and line, hot reload through `FileWatcher`
- [ ] 8. `Parallel` with an explicit policy and subtree reuse
- [ ] 9. Debugging: per-agent active path trace and an on-screen overlay
- [ ] 10. Scaling: a lower, staggered AI tick rate; event-driven aborts only if
      profiling justifies them

Around the tree:
- [ ] A perception system that writes the blackboard (sight and hearing), kept
      separate from the tree
- [ ] Optional hybrids, only if a game needs them: a utility-scored selector, an
      outer FSM for coarse modes, a planner that produces a subtree

## Deliverables
- An NPC example that patrols, chases the player on sight and returns to patrol,
  built from existing systems (movement, collision, animation) plus the BT system
- The same tree loaded from an XML file and editable without a restart
- An overlay that explains any agent's current behaviour on its own

## Explicitly out of scope
Machine-learning behaviour, and planners as a first-class system. Both are only
considered as the optional hybrids above once a concrete game needs them.
