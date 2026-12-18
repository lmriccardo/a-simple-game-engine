# UI Framework — Phase 1


*See [README](../README.md).
Other phases: [Phase 2](../later/retained-ui-and-animation.md) (retained-mode UI,
animation), [Phase 3](ui-styling.md) (styling, UI editor).*

## Goals
Immediate-mode UI and debug overlays — a dev tool that pays for itself immediately,
not just an MVP feature.

## Current state
No UI framework code exists yet, but its only two real dependencies already do:
`IRenderer::DrawRect` and text drawing via `Font`/`ITexture`
([02-Rendering Primitives](rendering-primitives.md)), plus
[04-Input Phase 1](input-system.md)'s `InputState` for mouse
hit-testing. Immediate-mode UI is fundamentally `DrawRect` + `DrawString` + a mouse
position/click check every frame — all three pieces already exist.

## Design notes
- **Immediate-mode, not retained-mode.** No widget tree, no persistent UI objects —
  a button is a function called once per frame that draws a rect + label and
  returns whether it was clicked this frame (via
  [InputState](input-system.md)'s `IsMouseButtonPressed` +
  `GetMousePosition` hit-test), the classic immediate-mode pattern. Matches this
  phase's "nearly free" framing — no new persistent state to manage.
- **Debug overlay (FPS, entity inspector) as the first real consumer** — it's a dev
  tool, not gameplay UI, so it's low-risk to build first and immediately useful
  (FPS from [01-Core Engine](core-engine.md)'s `time::DeltaTime()`, entity
  count/inspector from [03-ECS](entity-component-system.md)'s `Registry`).

## Tasks
- [x] UI primitives: label, button, checkbox, slider — built as ECS components
      (`UILabel`, `UIButton`, `UICheckbox`, `UISlider`, over a shared `UIRect` +
      `Interactable`), created through the `CreateLabel`/`CreateButton`/
      `CreateCheckbox`/`CreateSlider` factories and resolved each frame by
      `UISystem` from a `UIHitList`
- [x] Panel container: `UIPanel` / `CreatePanel`, a (optionally bordered)
      background that groups its children
- [x] Label text: font atlas resolved as a first-class asset, vertical alignment,
      multi-line and word-wrapped text
- [x] A minimal layout helper: `UILayoutSystem` + `UILayoutItem` place and size a
      `UIPanel`'s children in sibling order
- [x] Progress bar: `UIProgressBar` component + `CreateProgressBar` factory
      (filled fraction of a `UIRect`, non-interactive)
- [x] Debug overlay: FPS counter, entity count (from
      [03-ECS](entity-component-system.md)'s `Registry`)

## Deliverables
- At least one example showing an immediate-mode debug overlay (FPS + entity count)
- A button/toggle usable from example code without hand-rolling hit-testing

## Explicitly out of scope for Phase 1
Retained-mode UI, animation support ([Phase 2](../later/retained-ui-and-animation.md));
CSS-like styling, a UI editor ([Phase 3](ui-styling.md)).
