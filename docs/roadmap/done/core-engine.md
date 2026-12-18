# Core Engine — Phase 1


*See [README](../README.md). Single-phase
system; no `phase-2`/`phase-3` doc exists for it.*

## Goals
Build the foundational runtime.

## Tasks
- [x] Create application layer
- [x] Window management
- [x] Main loop
- [x] Timing system
- [x] Threading utilities
- [x] Logging system
- [x] Memory allocator
- [x] Config system
    1. ✅ TOML support parser and value provider
    2. ✅ Generic configuration manager
    3. ✅ FileWatcher + generic filesystem utilities (cross-platform)
    4. ✅ Hot-Reload support into the configuration manager
    5. ✅ Configuration Writing back to the file
- [x] Error system
- [x] Simple profiling system

## Milestones

*Note: these two milestones predate the roadmap's global phase-N numbering and
are historical sub-steps within this system's single Phase 1, not a roadmap-wide
Phase 2/3 — renamed to "Milestone" to avoid the clash.*

### Milestone 1

*Status:* ✅ **COMPLETED**

- Window opens
- Engine loop runs
- Delta time works

### Milestone 2

*Status* : ✅ **COMPLETED**

- Logging + profiler
- Thread-safe systems
- Hot reload support

## Deliverables
- Stable runtime
- Modular architecture