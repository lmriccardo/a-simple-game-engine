# Asset Pipeline — Phase 2

**Status:** Partly done. The path-keyed cache is in; async loading is open.

*Priority: Tier 1 follow-on — worth doing once real content makes load times/memory
visible. See [README](../README.md). Other phases:
[Phase 1](../done/asset-pipeline.md) (asset-handle concept),
[Phase 3](someday.md#asset-pipeline-live-reload) (live reload).*

## Goals
Stop reloading and re-decoding the same asset every time it's referenced, and stop
blocking the main loop while a large asset decodes.

## Design notes
- **Caching** keyed by the asset-handle's path (from [Phase 1](../done/asset-pipeline.md))
  — a second reference to the same path returns the already-loaded value instead of
  re-decoding. Only useful once something actually loads the same asset twice; no
  current example does.
- **Async streaming** needs somewhere to run the decode off the main thread —
  [01-Core Engine](../done/core-engine.md)'s existing `ThreadPool`
  (`Core/Concurrent/ThreadPool.hpp`) is the natural fit, avoiding a second thread-pool
  implementation just for asset loading.

## Tasks
- [x] Path-keyed asset cache, sitting on top of Phase 1's handle type
- [ ] Async loading built on the existing `ThreadPool`, returning a handle that's
      valid immediately but not yet loaded (a future/promise-shaped result)

## Deliverables
- Loading the same asset path twice returns the cached instance
- At least one asset type loadable asynchronously without blocking the frame loop

## Explicitly out of scope
Live reload — see [Phase 3](someday.md#asset-pipeline-live-reload).
