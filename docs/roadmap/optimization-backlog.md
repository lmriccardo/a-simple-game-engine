# Optimization backlog

Known performance costs, noted so they are not forgotten. None of these has been
measured yet: **profile first** (time `RenderSystem`, count draw calls per frame
on the heaviest scene) and only fix what shows up. Hundreds of drawables per
frame are fine as is; this list matters from a few thousand entities up.

## Rendering (`src/ASGE/Game/Systems/RenderSystem.cpp`)

- [ ] **Per-frame `drawItems` vector.** Rebuilt every frame with no `reserve`.
  Keep it as a member/resource and `clear()` it, or reserve the last frame's size.
- [ ] **`ResolveRenderInfo` walks the `Hierarchy` chain recursively** for every
  entity every frame. Cache the resolved layer / y-sort / owner and recompute
  only when `RenderInfo` or `Hierarchy` changes.
- [ ] **Repeated component lookups.** Each `UIRect` does up to six
  `GetComponent` calls (one per widget type) plus a `UIPanel` lookup in `Draw`;
  each sprite does extra `UIRect` lookups in `Collect`. Fetch once per entity
  (or iterate a view of the widget type) instead of probing.
- [ ] **Batching breaks under y-sort.** Draws are ordered by layer / y / entity,
  not by texture, so interleaved textures split SDL's automatic batches. Use
  texture atlases for sprites that share a layer.
- [ ] **Screen-space UI is never culled.** Only world-space items are tested
  against the visible rect.
- [ ] **Check `DrawCircle`.** Not reviewed; confirm it is not drawn point by point.

## Strings (`StringView` migration follow-up)

Done: `AssetPool`, the texture cache and the `AssetManager` / VFS lookups take
`StringView`, so a cache hit no longer allocates.

Left as is on purpose (they run on a cache miss, next to file I/O):

- [ ] `VirtualFileSystem::Resolve`, `SplitRoot`, `IsMounted` still build a
  normalized `String` (`NormalizeVirtualPath`). If a profile ever shows `Resolve`
  or `Exists` called per frame or per entity, normalize only when the path
  contains a backslash or a leading/trailing slash, or into a small stack buffer.
- [ ] `Mount` / `Unmount` still take `StringCRef` (setup only).

## Not planned

- **Moving math to the GPU.** `SDL_Renderer` has no compute or shaders, the
  per-frame math is microseconds on the CPU, and the upload/readback cost
  outweighs the gain at this scale. Revisit only for very large uniform workloads
  (tens of thousands of particles, a big tilemap drawn as one batch) or for
  post-processing, which would need `SDL_GPU` rather than `SDL_Renderer`.
- Before any of the above, prefer the thread pool for independent CPU work
  (culling, transform propagation, collision broadphase).
