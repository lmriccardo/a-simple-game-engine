# UI Framework — Phase 3
<!-- name: UI Styling and States -->


*See [README](../README.md). Other phases:
[Phase 1](ui-framework.md) (immediate-mode, debug overlays),
[Phase 2](../later/retained-ui-and-animation.md) (retained-mode UI, animation).*

## Goals
A declarative styling layer for retained-mode UI, and a visual editor for building
UI without hand-writing layout code.

## Design notes
Both are significant tooling investments that only pay off once
[Phase 2](../later/retained-ui-and-animation.md)'s retained-mode UI is in real use across
multiple screens/menus with enough repeated styling to make a stylesheet-like layer
worth it. Stays unscoped until then.

## Tasks
- [x] Sprite-driven widget styling: a `Sprite` on a widget replaces its
      background fill, drawn into the `UIRect`, with nine-slice margins and
      per-side panel insets
- [x] Per-state appearance (`UIStateAppearance`): a texture, crop, tint or text
      look for normal/hover/pressed/disabled (and checked) on buttons and
      checkboxes
- [x] Editor authoring for the above: sprite nine-slice, a `UIStateAppearance`
      inspector with a state preview and a crop picking panel, and a progress
      bar in `Create UI Element`

## Explicitly out of scope
Shared styles (a stylesheet-like layer), a focused state and per-state looks for
sliders: revisit once several screens repeat the same looks or a game needs them.
