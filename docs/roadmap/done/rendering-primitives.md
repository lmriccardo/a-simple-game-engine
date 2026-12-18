# Rendering Primitives — Phase 1


*See [README](../README.md). Single-phase
system; no `phase-2`/`phase-3` doc exists for it.*

## Goals
Extend `IRenderer` with the minimum primitive set needed to draw a scene:
filled/outline shapes, lines, textures, text.
 
## Tasks
 
- [x] Filled rectangle
- [x] Line
- [x] Circle
- [x] Texture
- [x] Text

## Milestones
 
### Step 1 — Shapes

*Status:* ✅ **Done**

- Filled rect
- Line
- Circle (outline + filled)

### Step 2 — Assets on screen

*Status:* ✅ **Done**

- Texture load + draw
- Font load + text draw

### Step 3 — Validate

*Status:* ✅ **Done**

- Single demo scene: colored shapes + a sprite + a text label, one frame,
  confirms the full `IRenderer` surface works together

## Deliverables
- `IRenderer` interface extended with the above methods
- `SDLRenderer` implementations
- `ITexture` / `IFont` handle types with clear ownership
- Demo/sanity-check scene exercising all primitives