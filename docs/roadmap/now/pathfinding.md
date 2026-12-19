# Pathfinding

*Priority: Tier 3, with [behaviour trees](behaviour-trees.md): worth doing once
there are NPCs that must reach somewhere. Not MVP: an MVP game can walk NPCs along
authored `Path`s. See [README](../README.md). Related: [Physics follow-ons](physics-follow-ons.md)
(ray casts, used for line of sight and smoothing),
[Profiling](profiling.md) (the query budget).*

## Goals
Let an entity ask "get me from here to there" and have the engine find a route
around obstacles, then walk it. A route search produces a `Path`, so the existing
follower does the walking.

## Current state
**Following exists, finding does not.** `Path` (Catmull-Rom or linear waypoints, see
[beyond the roadmap](beyond-the-roadmap.md) item 10), `PathFollow` and
`PathFollowingSystem` move an entity along its parent's route, expose a heading
for animation, and can pause and resume. The route is always authored by hand.
There is no navigation data, no graph search, no steering and no avoidance. There
is also no tilemap component, so a grid cannot be read from tiles yet.

## Design notes
- **Grid first, navmesh only if a game needs it.** A uniform grid fits a 2D engine:
  it is trivial to build, query and debug, and an editor can paint it. A navmesh
  (convex polygons from the collider outlines) handles large open maps and
  arbitrary angles better, but needs polygon clipping, a funnel pass and a far
  bigger test surface. The grid is built behind a small `NavData` interface so a
  mesh can replace it without touching callers.
- **Navigation data is a resource, not a component on every agent.** One `NavGrid`
  per scene: origin, cell size, a walkability layer and a per-cell cost. Agents hold
  a request, not a copy.
- **Walkability comes from three sources**, applied in order: an authored layer
  (painted in the editor), `Collider`s flagged as obstacles, and runtime blockers.
  Cell size and agent radius decide whether a gap is passable; inflate obstacles by
  the radius rather than testing a circle per node.
- **A\* over the grid** with a binary-heap open set and a generation-stamped closed
  set, so a search never clears or reallocates the whole map. 4-way and 8-way
  movement, with corner cutting forbidden. Octile heuristic for 8-way, Manhattan
  for 4-way; weights per cell give "prefer the road" without a second algorithm.
- **Requests are asynchronous-looking, synchronous at first.** An entity carries a
  `PathRequest` (goal, status) and gets a `PathFollow` target on `Found` or a
  `Failed` status it can react to. A system drains the queue under a per-frame time
  budget, so a hundred agents repathing in one frame cannot spike it.
- **A found route is a polyline of cells; smoothing turns it into a path.** String
  pulling with line-of-sight checks (the grid or a ray cast) removes the staircase,
  then the result feeds `Path` in linear mode, or Catmull-Rom when corners should
  round off.
- **Moving obstacles invalidate routes.** Mark a cell blocked or unblocked and bump
  a region version; followers compare versions and repath only when their own route
  crosses a changed cell. No global "recompute everything".
- **Steering is separate from the route.** Following gives a direction; arrive,
  separation and a simple local avoidance adjust the velocity so crowds do not stack
  on one waypoint. It reads and writes `Velocity`, like `PathFollowingSystem`.
- **Engine vs. game boundary.** The engine owns grid, search, requests and
  steering. The game decides when to ask and what a failed route means, usually from
  a [behaviour tree](behaviour-trees.md) leaf that sets a goal and waits for `Found`.

## Tasks
Each step ends in something testable; steps 0 to 4 are the usable minimum.
- [ ] 0. Settle the decisions above (grid vs. mesh, `NavData` seam, how obstacles
      are marked, request model) and write down the agent-radius rule
- [ ] 1. `NavGrid`: cells, walkability and cost, world/cell conversion, a unit-test
      fixture from ASCII maps, no ECS
- [ ] 2. A\* on a `NavGrid`: heap open set, generation-stamped closed set, 4/8-way,
      no corner cutting; tested on solvable, blocked and weighted maps
- [ ] 3. Build the grid from the scene: authored layer plus obstacle `Collider`s,
      inflated by the agent radius
- [ ] 4. `PathRequest` component and `PathfindingSystem`: a per-frame time budget,
      `Found` fills a `Path` that `PathFollow` walks, `Failed` is observable
- [ ] 5. Smoothing: line-of-sight string pulling over the grid, then optional
      Catmull-Rom; compared against raw cell paths in a test
- [ ] 6. Dynamic obstacles: block and unblock cells at runtime, region versions,
      repath only the routes that cross a change
- [ ] 7. Steering: arrive and separation on `Velocity`, then local avoidance
- [ ] 8. Editor: paint and view the nav layer, an overlay of the grid and a selected
      agent's route, a bake action that rebuilds from colliders
- [ ] 9. Debug and profiling: query counts and time per frame, nodes expanded,
      an on-screen route trace
- [ ] 10. Scaling, only if profiling asks for it: hierarchical search over grid
      clusters, jump point search on uniform maps, a worker-thread query queue
- [ ] 11. Navmesh behind `NavData`, only if a game needs open maps or arbitrary
      angles: build from outlines, funnel pass, off-mesh links

## Deliverables
- An NPC example that walks to a clicked point around walls and boxes, repaths when
  a door closes, and queues politely at a doorway
- The nav grid painted in the editor and rebuilt from colliders without a restart
- A debug overlay that shows the grid, the search and any agent's current route

## Explicitly out of scope
3D navigation, flow fields for thousands of agents and full crowd simulation. They
are considered only if a concrete game needs them, after step 10.
