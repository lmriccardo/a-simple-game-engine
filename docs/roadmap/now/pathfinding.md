# Pathfinding

*Priority: Tier 3, with [behaviour trees](../later/behaviour-trees.md): worth doing once
there are NPCs that must reach somewhere. Not MVP: an MVP game can walk NPCs along
authored `Path`s. See [README](../README.md). Related: [Physics follow-ons](../later/physics-follow-ons.md)
(ray casts, used for line of sight and smoothing),
[Profiling](../later/profiling.md) (the query budget).*

## Goals
Let an entity ask "get me from here to there" and have the engine find a route
around obstacles, then walk it. A route search produces a `Path`, so the existing
follower does the walking.

## Current state
**A route can be searched, but no entity asks for one yet.** A scene with a `NavArea` gets a
`NavGrid` (traversal cost per cell, obstacle layers, a blocked-cell index), baked
from every entity carrying `NavObstacle`, a `Collider` and a `Transform`.
`NavBakeSystem` keeps it in step as obstacles are added, moved or removed, and the
editor previews it live. `search::AStarGraph` in `Core/Search` runs A\* over any
graph; `NavGridGraph` and `NavGridQueryFilter` adapt the grid to it for an agent
with a layer mask and a rectangular footprint. The preview simulates it between
two clicked cells. Following exists too: `Path`, `PathFollow` and
`PathFollowingSystem` move an entity along an authored route.

There is no path request, steering or avoidance yet. There is also no
tilemap component, so a grid cannot be read from tiles.

## Design notes
- **Grid first, navmesh only if a game needs it.** A uniform grid fits a 2D engine:
  it is trivial to build, query and debug, and an editor can paint it. A navmesh
  (convex polygons from the collider outlines) handles large open maps and
  arbitrary angles better, but needs polygon clipping, a funnel pass and a far
  bigger test surface. The grid is built behind a small `NavData` interface so a
  mesh can replace it without touching callers.
- **Navigation data is a resource, not a component on every agent.** A scene's
  `NavArea` holds the settings (origin, cell count, cell size, connectivity, base
  cost) and one `NavigationState` resource holds the baked grid. Agents hold a
  request, not a copy.
- **Walkability comes from three sources**, applied in order: an authored layer
  (painted in the editor), `Collider`s on entities marked `NavObstacle`, and runtime
  blockers. Terrain cost and obstacle layers are stored apart, so removing an
  obstacle leaves the cell's cost as it was. A search picks the layers that block it.
- **Agent size is checked by the search, not baked in.** An agent is a rectangle
  of cells around its centre, tested against the blocked-cell index at each node,
  so one grid serves every size. Blocked terrain stops every agent; obstacles stop
  only the layers in its mask. The index must be rebuilt before a search.
- **A\* is generic; the grid is one graph.** The graph lists neighbours and the
  query filter gives traversability, step cost and heuristic. The open set is a
  binary heap and visited nodes are generation-stamped, held only for the nodes a
  search reaches. 4-way and 8-way movement, with corner cutting forbidden. The
  filter's heuristic is a template parameter, Octile by default; weights per cell
  give "prefer the road" without a second algorithm.
- **Requests are asynchronous-looking, synchronous at first.** An entity carries a
  `PathRequest` (goal, status) and gets a `PathFollow` target on `Found` or a
  `Failed` status it can react to. A system drains the queue under a per-frame time
  budget, so a hundred agents repathing in one frame cannot spike it.
- **A found route is a polyline of cells; smoothing turns it into a path.** String
  pulling with line-of-sight checks (the grid or a ray cast) removes the staircase,
  then the result feeds `Path` in linear mode, or Catmull-Rom when corners should
  round off.
- **Moving obstacles invalidate routes.** Only the area around a changed obstacle
  is rebaked and the grid's version goes up. Followers will repath only when their
  own route crosses a changed cell. No global "recompute everything".
- **Steering is separate from the route.** Following gives a direction; arrive,
  separation and a simple local avoidance adjust the velocity so crowds do not stack
  on one waypoint. It reads and writes `Velocity`, like `PathFollowingSystem`.
- **Engine vs. game boundary.** The engine owns grid, search, requests and
  steering. The game decides when to ask and what a failed route means, usually from
  a [behaviour tree](../later/behaviour-trees.md) leaf that sets a goal and waits for `Found`.

## Tasks
Each step ends in something testable; steps 0 to 4 are the usable minimum.
- [ ] 0. Settle the remaining decisions (the `NavData` seam, the request model);
      grid over mesh, `NavObstacle` marking and the agent-size rule are settled
- [x] 1. `NavGrid`: cells, walkability and cost, obstacle layers, world/cell
      conversion, unit tests from ASCII maps, no ECS
- [x] 2. A\* on a `NavGrid`: generic search, heap open set, generation stamps, 4/8-way,
      no corner cutting; tested on solvable, blocked and weighted maps
- [ ] 3. Build the grid from the scene
  - [x] `NavArea` component and obstacle `Collider`s, on their collision layers
  - [ ] Authored terrain layer
  - [x] Agent footprint checked during the search
- [ ] 4. `PathRequest` component and `PathfindingSystem`: a per-frame time budget,
      `Found` fills a `Path` that `PathFollow` walks, `Failed` is observable
- [ ] 5. Smoothing: line-of-sight string pulling over the grid, then optional
      Catmull-Rom; compared against raw cell paths in a test
- [ ] 6. Dynamic obstacles
  - [x] Obstacles added, moved or removed at runtime update the grid and its version
  - [ ] Region versions; repath only the routes that cross a change
- [ ] 7. Steering: arrive and separation on `Velocity`, then local avoidance
- [ ] 8. Editor
  - [x] Edit `NavArea` and `NavObstacle`; size the area from the game window, a
        sprite or an image
  - [x] Live grid preview with a filter per layer
  - [x] Path simulation in the preview: start, goal, mask, agent radius,
        heuristic and expanded cells
  - [ ] Paint the nav layer; show a selected agent's route
- [ ] 9. Debug and profiling: query counts and time per frame, nodes expanded,
      an on-screen route trace
- [ ] 10. Scaling, only if profiling asks for it: hierarchical search over grid
      clusters, jump point search on uniform maps, a worker-thread query queue
- [ ] 11. Navmesh behind `NavData`, only if a game needs open maps or arbitrary
      angles: build from outlines, funnel pass, off-mesh links
- [ ] 12. Nav modifiers: areas that raise or lower the cost of the cells they cover,
      or block them, and can be switched on and off at runtime (mud, fire, a closed
      door)
- [ ] 13. Static obstacles, only if profiling asks for it: mark a `NavObstacle` as
      never moving, so it is baked once and left out of the per-frame check

## Deliverables
- An NPC example that walks to a clicked point around walls and boxes, repaths when
  a door closes, and queues politely at a doorway
- The nav grid painted in the editor and rebuilt from colliders without a restart
- A debug overlay that shows the grid, the search and any agent's current route

## Explicitly out of scope
3D navigation, flow fields for thousands of agents and full crowd simulation. They
are considered only if a concrete game needs them, after step 10.
