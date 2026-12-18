# Someday

*Meta doc, no phase. The later phases of each system, kept together instead of one
file each. None of this is scheduled: every entry names what would have to change
before it is worth starting. See [README](README.md) for what is being worked on.*

Earlier phases of the same systems: [Phase 1](phase-1/) is the MVP scope and
[Phase 2](phase-2/) the follow-ons. The UI styling layer, the one later phase that
was built, is [phase-3/09.3-ui-framework.md](phase-3/09.3-ui-framework.md).

## Input: touch

**Goal:** touch input, for whenever a mobile or touch target platform is in scope.

**Trigger:** [00-overview](00-overview.md) lists Windows, Linux and macOS as targets
and none needs touch. Sketching an API before a touch-capable platform is added to
that list would be guessing at hardware and gesture requirements.

Follows [Input Phase 2](phase-2/04.2-input-system.md) (gamepad, remapping).

## Asset pipeline: live reload

**Goal:** reload an asset in a running game as soon as its source file changes on
disk: edit a texture or a TOML config and see it update without a restart. A
development convenience, not a shipping feature.

**Starting point:** the infrastructure exists. The configuration hot-reload in
[Core Engine](phase-1/01.1-core-engine.md) already wires `Core/Filesystem/FileWatcher.hpp`
to `Core/Patterns/Signal.hpp`. Reuse that watch, notify and reparse loop with the
asset cache from [Asset Pipeline Phase 2](phase-2/05.2-asset-pipeline.md) as the
thing being invalidated.

**Tasks**
- [ ] Wire `FileWatcher` to invalidate and reload cache entries when their source
      file changes
- [ ] Propagate the reload to whatever holds the handle (for example re-upload a
      changed texture to the GPU), the part specific to each asset type

**Deliverable:** editing an asset file on disk updates it in a running example for
at least one asset type; texture is the natural first.

## Scene management: world streaming

**Goal:** stream parts of a large world in and out based on the player's position,
instead of loading everything up front.

**Trigger:** every example is a single fixed-size screen. Wait until
[additive loading](phase-2/06.2-scene-management.md) is in real use and a world
grows past what fits comfortably in memory at once.

## Physics: soft body and vehicles

**Goal:** soft body and vehicle physics, for a specific gameplay feature that needs
either.

**Trigger:** both are specialized simulation modes with real cost (constraint
solvers, wheel and suspension models) that no example or planned feature needs.

Follows [Physics Phase 2](phase-2/07.2-physics-system.md).

## Audio: DSP effects and reverb zones

**Goal:** signal-processing effects (filters, echo) and zone-based reverb.

**Trigger:** polish on top of [spatial audio](phase-2/08.2-audio-system.md), not a
functional gap. Wait for a concrete audio-design requirement.

## Scripting: managed scripting and runtime reload

**Goal:** managed (non-C++) scripting for gameplay logic, and hot reload of scripts
without restarting the game.

**Open decisions**
- **The language is not chosen.** Lua is the traditional light embed for a C++
  engine; C# or Python bindings cost much more in build and packaging. Evaluate
  against real authoring pain once the native `Script` component from
  [Scripting & Events Phase 2](phase-2/11.2-scripting-and-events.md) is in use.
- **Runtime reload** depends on the chosen embedding supporting it cleanly. It
  constrains the language choice; it is not a separate task.

**Tasks**
- [ ] Evaluate embedding options against real authoring pain from native scripting
- [ ] Binding generation for the chosen language (expose components and systems)
- [ ] Runtime script reload

**Deliverables:** a documented choice of language and why, and an example with
gameplay logic written in it.

## Networking: prediction and interpolation

**Goal:** hide network latency with client-side prediction and interpolation between
replicated state updates.

**Trigger:** only if multiplayer becomes a real goal, the basic replication of
[Networking Phase 2](phase-2/12.2-networking.md) is in place, and it visibly needs
smoothing.

**Tasks**
- [ ] Client-side prediction for locally controlled entities
- [ ] Interpolation and extrapolation for remote entities between updates

## Networking: dedicated servers and rollback

**Goal:** dedicated (non-P2P) servers and rollback netcode.

**Trigger:** only if multiplayer is a live goal. Rollback is specific to genres such
as fighting games and competitive action; skip it unless this engine ends up
targeting one.

## Optimization: streaming and ECS cache layout

**Goal:** a deep performance pass once there is real content to profile.

**Why last:** it needs data that does not exist yet, real numbers from
[`TimingProfiler`](phase-1/13.1-optimization.md) on an actual game, not a synthetic
benchmark. ECS cache optimization is the archetype and chunked storage of
[ECS Phase 2](phase-2/03.2-entity-component-system.md); this entry is the trigger for
that work, not a separate task. See also [the optimization backlog](optimization-backlog.md).

**Tasks**
- [ ] Profile real content once it exists and let the data pick what to optimize
- [ ] If profiling shows ECS storage is the bottleneck, start archetype storage
- [ ] Streaming optimizations, once [world streaming](#scene-management-world-streaming)
      exists to optimize

Never optimize without profiling data that justifies it.

## Documentation: the full engine manual

**Goal:** a comprehensive manual: architecture, every subsystem in depth,
contribution guidelines.

**Trigger:** once most systems have landed and stabilized. A manual written against
an engine that is still changing goes stale faster than it can be maintained, the
failure mode the "continuous, not a single pass" approach of
[Documentation](phase-1/14.1-documentation.md) exists to avoid.
