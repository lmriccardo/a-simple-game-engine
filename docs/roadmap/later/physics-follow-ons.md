# Physics System — Phase 2

**Status:** Not started.

*Priority: Tier 2 follow-on. See [README](../README.md). Other phases:
[Phase 1](../done/physics-system.md) (AABB, gravity, collision response),
[Phase 3](someday.md#physics-soft-body-and-vehicles) (soft body, vehicle physics).*

## Goals
Fast-moving entities that don't tunnel through thin colliders, a way to query the
world without a physical entity (raycasts), a broad phase that scales past a
handful of colliders, and a purpose-built controller for the most common gameplay
archetype (a player character).

## Design notes
- **Continuous collision detection (CCD)** only matters once
  [Phase 1](../done/physics-system.md)'s discrete per-frame AABB check
  actually produces visible tunneling — fast projectiles or thin walls. Not worth
  building preemptively.
- **Character controller** is a special-cased, non-physical movement mode (the
  player doesn't tumble like a ragdoll) built on top of Phase 1's collision
  detection, not full rigid-body dynamics — most 2D platformers/top-down games want
  this over "the player is just another `Rigidbody`".

- **Broad phase.** A grid and a QuadTree rebuild every frame, which costs O(n) even
  when most colliders never move. A **dynamic AABB tree** (design notes:
  `docs/theory/Dynamic AABB Trees Theory and Implementation Notes.pdf`) keeps its
  structure between frames: leaves store a "fat" box (tight box plus a margin and a
  velocity-predicted extension), and the tree is only touched when a collider
  escapes it. Insertion picks a sibling with the surface area heuristic, height
  rotations keep depth near log n, and a moved leaf keeps its handle. It also
  answers ray casts and region queries directly. As in Box2D, one tree per body
  type: a static tree (zero margin, built in bulk, only queried) and a dynamic tree
  that gets the per-frame moves; movers query both and static-vs-static is never
  tested.
- **Measure before choosing.** A spatial grid is the simpler candidate. Benchmark
  grid, QuadTree and AABB tree on a mostly-static scene (about 1000 static, 20
  moving) and on an all-moving stress scene: update and query cost, pairs found (all
  must agree), nodes visited and tree height. The tree may lose the stress case to a
  grid, and a result that says so is a valid outcome.

## Tasks
- [ ] Continuous collision detection for fast-moving `Rigidbody` entities
- [ ] Raycast query API against the `Collider` set, independent of `Rigidbody`
- [ ] Spatial grid broad phase, with a benchmark against the existing QuadTree
- [ ] Dynamic AABB tree (`Insert`, `Remove`, `Move`, `Query`, `RayCast`) with
      fat-box margins and height-based balancing, wired into `CollisionSystem` for
      moved entities only, and ray casts through it
- [ ] Size the QuadTree from the active camera and a world-extent resource, if it
      stays in use
- [ ] Character controller: slope/step handling, grounded checks, built on
      Phase 1's `Collider`

## Deliverables
- A raycast API usable from gameplay code without spawning an entity
- A broad phase chosen from benchmark numbers, with the comparison written down
- A character controller at least one example uses for player movement instead of
  raw `Rigidbody` velocity

## Explicitly out of scope
Soft body and vehicle physics — see [Phase 3](someday.md#physics-soft-body-and-vehicles).
