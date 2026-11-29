# Plan — Editor: Dock the Entities and Inspector Panels

Vikunja: ASGE › Editor #12 *"Editor: Refactoring Entities and Ispector Panels"*.

Goal: the Entities panel is docked to the left edge and the Inspector to the
right edge. Both stop at the top of the bottom "Assets & Log" panel, can be
resized in width only, can't collapse or minimize, never truncate labels, and
the scene viewport fills exactly the space between them. The floating
**Scene** panel moves into a new `View > Scene` submenu. The **Asset
Inspector** windows are not touched.

## Where the code is today

| Piece | Code | Today |
|---|---|---|
| Entities | `DrawEntityListPanel`, `editor/Inspector.cpp:1441` | floating, right side, `pos (rightX, 95)`, `300x160` first use |
| Inspector | `DrawInspectorPanel`, `editor/Inspector.cpp:1612` | floating, right side, `pos (rightX, 265)`, fills to the window bottom (behind the bottom panel); **returns early, draws nothing, when no entity is selected** |
| Scene | `ImGui::Begin("Scene")`, `editor/main.cpp:1953-2062` | floating, right side top; entity count, rename field, Set Main Scene, Delete Scene + its modal |
| Width | `kEditorPanelWidth = 300`, `kEditorPanelRightMargin = 10`, `editor/Inspector.hpp:18` | `constexpr` |
| Re-anchoring | `AnchorCondOnResize()` (`Inspector.cpp:84`), `lastDisplaySize` (`main.cpp:759`) | snap only when the window size changes |
| Bottom panel | `DrawBottomPanel`, `editor/BottomPanel.cpp`; state in file-local `g_Height` / `g_Minimized` | top edge = `DisplaySize.y - height`; drawn **after** Entities/Inspector (`main.cpp:2738` vs `2222`/`2659`) |
| Render viewport | `main.cpp:1296` | whole window, origin (0,0) |
| HUD row | `main.cpp:2074` | centered on `DisplaySize.x * 0.5` |
| Prefab editor | `DrawInspectorPanel(..., inEmbedded = true)` | draws inside its modal, must stay that way |

Safe to shrink the viewport: every editor conversion goes through the
viewport-aware `ScreenToWorld`/`WorldToScreen(camera, viewport, ...)`
(`main.cpp`, `ViewportOverlay.cpp`). The ImGui SDL renderer backend sets its
own full-window viewport before drawing (`imgui_impl_sdlrenderer3.cpp:96`), so
the UI isn't clipped by it.

## Design

- **One layout struct owned by `main`**, replacing the two `constexpr`s in
  `Inspector.hpp`:
  ```cpp
  struct DockLayout
  {
      float m_LeftWidth  = 300.0f; // Entities panel width
      float m_RightWidth = 320.0f; // Inspector panel width
  };
  ```
  Both draw functions take a `DockLayout&` and write back the width the user
  dragged to. [#13 Preferences](editor-preferences-and-saving.md) will save
  this struct later. This task keeps it in memory only.
- **Docked rect computed each frame:** top = `ImGui::GetFrameHeight()` (menu
  bar), bottom = bottom panel top. Left panel at `x = 0`, right panel at
  `x = DisplaySize.x - m_RightWidth`. Position and height are set with
  `ImGuiCond_Always`. Width uses `ImGuiCond_Always` from `DockLayout`, then
  `ImGui::GetWindowWidth()` is read back after `Begin`, the same trick
  `BottomPanel` uses for `g_Height`.
- **Width-only resize:** `SetNextWindowSizeConstraints({minW, h}, {maxW, h})`
  with `h` fixed. Flags: `NoMove | NoCollapse | NoBringToFrontOnFocus`. Keep the
  title bar for the panel name (the task bans collapsing, not titles).
  `maxW` = display width − the other panel − a minimum viewport width (e.g.
  200), so the two panels can never meet.
- **Bottom panel top from outside:** add
  `float BottomPanelHeight() noexcept` to `BottomPanel.hpp`, returning
  `g_Minimized ? minimized : g_Height`. While the bottom panel is being
  dragged this lags one frame, which matches the existing `hudGroupWidth`
  lag. Moving `DrawBottomPanel` earlier in the frame would be riskier, since
  its result is consumed further down.
- **Viewport = central rect:** at `main.cpp:1296` set
  `Viewport{ left, menuBar, displayW - left - right, bottomTop - menuBar }`
  instead of the whole window. It uses last frame's layout (it runs before
  `NewFrame`). That one-frame lag isn't visible.
- **Readable labels:** in both panels, `PushItemWidth(-kLabelColumn)` so
  widgets shrink and the label column stays fixed. Min panel width =
  `kLabelColumn + kMinWidgetWidth`. `kLabelColumn` comes from
  `CalcTextSize` of the longest label each panel draws (find it during
  implementation; the Entities toolbar buttons count too). The Entities panel
  also needs its button row to fit, so its min width is the max of that and
  the toolbar's width.
- **Inspector always drawn when docked.** With nothing selected it shows "No
  entity selected" instead of returning early, so the viewport doesn't
  jump in width on every selection change. `inEmbedded` keeps today's
  early-return and skips all docking code.
- **`View > Scene` submenu** replaces the floating window. It holds the entity
  count (disabled text), `Rename Scene...`, `Set Main Scene` (disabled when
  already main, check mark when it is), and `Delete Scene...`. The whole submenu
  is disabled with no active scene. Rename and Delete open **modals drawn at
  top level** through flags (`openRenameSceneModal`, `openDeleteSceneModal`),
  the same pattern as `openGridModal`. An `InputText` inside a menu would lose
  its commit when the menu closes, and a popup opened from inside a menu
  closes with it.

## Steps

### 1. Layout plumbing
- [ ] `DockLayout` struct in `Inspector.hpp`. Delete `kEditorPanelWidth` and
      `kEditorPanelRightMargin` (grep for remaining users).
- [ ] `BottomPanelHeight()` in `BottomPanel.{hpp,cpp}`.
- [ ] Small shared helper (file-local in `Inspector.cpp`, or inline if only two
      lines) that returns the docked `top`/`height`.

### 2. Entities panel → left
- [ ] `DrawEntityListPanel(..., DockLayout&)`: position `(0, top)`, fixed
      height, width constraints, flags above, write back `m_LeftWidth`.
- [ ] `PushItemWidth(-kLabelColumn)`/`PopItemWidth` around its body; check
      that the toolbar and the group tree rows don't clip at min width.

### 3. Inspector panel → right
- [ ] `DrawInspectorPanel(..., DockLayout&)` (non-embedded path only):
      position `(displayW - m_RightWidth, top)`, fixed height, constraints,
      flags, write back `m_RightWidth`.
- [ ] Draw the empty state instead of returning early when not embedded.
- [ ] `PushItemWidth(-kLabelColumn)` around component sections; check the
      long ones (Animator, PathFollower, UI panel/layout, Collider) at min
      width.
- [ ] Remove `AnchorCondOnResize()` if nothing else uses it.

### 4. Scene panel → `View > Scene`
- [ ] Move the body of `main.cpp:1953-2062` into the View menu (`main.cpp:1522`)
      as described. The rename/delete logic moves unchanged into the two
      top-level modals: name-taken check, file move + groups file rename,
      `RenameActiveSceneWithGroups`, and delete → `UnloadScene` →
      `SwitchToScene` → `SaveProject`/`SyncCppProject`.
- [ ] Keep `sceneNameBuf`/`sceneNameBufSyncedIndex`. Seed the buffer when
      the rename modal opens instead of on active-scene change.
- [ ] Delete the old `Begin("Scene")` window and its `rightX` /
      `rightPanelAnchorCond` / `lastDisplaySize` block (`main.cpp:1905-1920`).

### 5. Viewport and HUD
- [ ] Central-rect `SetViewport` at `main.cpp:1296`.
- [ ] Center the HUD row on the central rect, not the whole window
      (`main.cpp:2074`).
- [ ] Check that viewport overlays (grid, colliders, gizmo, waypoints) are drawn
      to a draw list that sits *under* the docked panels, or clip them to the
      central rect with `PushClipRect`. The grid already derives its visible
      range from the viewport.
- [ ] Mouse picking/drag/zoom already ignore clicks on panels
      (`WantCaptureMouse`). Confirm a click in the central rect near a panel
      edge still picks correctly now that the viewport origin isn't (0,0).

### 6. Docs
- [ ] `docs/level_editor_roadmap/roadmap.md`: new phase entry (goal only).
- [ ] Doxygen updates on the changed signatures; `//` comments on
      `DockLayout` fields.
- [ ] Update the [#13 plan](editor-preferences-and-saving.md)'s `[Layout]`
      table: `LeftPanelWidth` / `RightPanelWidth` from `DockLayout`.
- [ ] `graphify update .`

## Manual test (editor-only: no engine ctest)
1. Open a project: Entities flush left, Inspector flush right, both from under
   the menu bar to the top of the bottom panel. Scene renders only between
   them.
2. Drag the bottom panel taller/shorter and minimize/restore it. Both docked
   panels follow, with no overlap.
3. Drag each panel's inner edge: width changes, height and position don't,
   can't go below the min (no clipped labels anywhere) or squeeze the viewport
   below its minimum. No collapse arrow.
4. Resize/maximize the window: everything re-anchors.
5. Select/deselect entities: the Inspector stays, the viewport doesn't jump.
6. Click-select, drag, zoom, waypoint and collider drawing near both panel
   edges: world positions match the cursor.
7. `View > Scene`: rename (including a name that's already taken), Set Main,
   Delete. Disabled without an active scene.
8. Prefab editor modal still shows its embedded inspector. Asset Inspector
   windows behave exactly as before.

## Out of scope
- Saving the widths (#13).
- ImGui docking branch / user-rearrangeable layout.
- Any change to the Asset Inspector windows.
