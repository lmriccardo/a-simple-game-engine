# ASGE Level Editor — Build Roadmap

Progressive implementation plan for an in-engine, Dear ImGui–based level
editor for ASGE. Each phase is a working, testable milestone — no phase
depends on unbuilt infrastructure from a later one. Follows ASGE's existing
principles: no speculative abstraction, prove the narrow case before
generalizing, single source of truth for serialization.

**Target shape:** a separate executable (`asge-editor`) linking `Core/`
directly (ECS, Video, Math, TOML, Filesystem) — no dependency on `Game/` or
`IGameState`. The editor edits a real `Registry` and saves through the exact
same `Serializer<T>` / `SceneManager` path the game uses. There is no
parallel schema, no parallel renderer.

---

## Phase 0 — Vendor & wire Dear ImGui

**Goal:** ImGui source present and building, no editor logic yet.

- [x] Vendored Dear ImGui (core + SDL3/SDLRenderer3 backends) alongside the
      other vendored libs (`stb_image`, `stb_truetype`, TOML parser).
- [x] New `asge-editor` CMake target, linking `Core` only — not `Game`.
- [x] Added an `IRenderer` accessor for the raw `SDL_Renderer*` the ImGui
      SDL3 backend needs directly.
- [x] Minimal `main()`: SDL3 + ImGui init, event loop rendering the ImGui
      demo window.

**Done when:** empty engine window with ImGui's demo window rendering on
top, no crashes on close.

---

## Phase 1 — Load a real scene into the editor

**Goal:** prove the editor operates on genuine engine state, not a mock.

- [x] Loads a real `.toml` scene via `SceneManager::Load` into a live
      `Registry` (hardcoded test path for now).
- [x] Runs the existing, unmodified render pipeline each frame.
- [x] Single "Scene loaded: N entities" ImGui text window.

**Done when:** a real authored `.toml` scene renders correctly inside the
editor executable, using the unmodified render pipeline.

---

## Phase 2 — Prove the round trip on one component: `Transform`

**Goal:** confirm select → edit → save → reload works end to end before
building any generalized machinery.

- [x] Screen→world picking via the renderer's own camera/viewport math.
- [x] Click-to-select against an entity's `Transform`/sprite bounds.
- [ ] Viewport drag-to-move — skipped; `DragFloat2` already covered editing.
- [x] Inspector `DragFloat2` mutating the live `Transform` directly, no copy.
- [x] Save goes through the unmodified `Serializer<Transform>` path.
- [x] Verified manually: edit position → save → reload in the real game
      shows the new position.

**Done when:** that manual verification passes — proves there's no schema
duplication.

---

## Phase 3 — Generalize the inspector to more component types

- [x] One `DrawInspector(T&)` free function per serializable component type
      — mirrors the `Serializer<T>` convention, no reflection system.
- [x] Entity list panel via the same fixed per-type `HasComponent` checks.
- [x] Selecting from the list drives the same inspector as viewport picking.

**Done when:** every currently-serializable component type is editable on
any selected entity, round-tripping through Phase 2's save path.

---

## Phase 4 — Visual collider overlays & basic gizmos

- [x] World-space coordinate grid overlay, panning/zooming with the camera.
- [x] `Collider` bounds drawn as translucent overlays, colored by layer.
- [x] Viewport free-drag to reposition a selected entity, unconstrained.
- [x] Translate gizmo with X/Y arrow handles for axis-locked movement.

**Done when:** collider placement/overlap and world position are readable
directly off the viewport, without switching to the running game.

---

## Phase 5 — Entity lifecycle: create, delete, duplicate

- [x] Create entity via the same `Registry::Create` + component path
      gameplay code uses, tagged with `SceneId` so Save doesn't drop it.
- [x] Delete selected entity.
- [x] Duplicate selected entity, copying every present component.
- [x] File > New resets to a genuinely empty scene.
- [x] File > Save As prompts for a destination and retags `SceneId`.

**Done when:** a level can be authored from an empty scene and saved to a
new file of its own.

---

## Phase 6 — Editor polish: component editing, native dialogs, diagnostics

- [x] Add/remove components on an existing entity from the Inspector, via a
      shared type-erased `Has`/`Add`/`Remove` table.
- [x] No scene auto-loaded on startup — opens empty, like File > New.
- [x] Save/Save As/Open go through native OS file dialogs.
- [x] Editor window/taskbar icon set from the project logo.
- [x] In-editor log console wired to `Logger::OnLog` (fixed a real engine
      bug along the way: `FormatTimestamp` ignored its own argument).
- [x] Log panel anchored to the window edges, with error/warning badges and
      a "Save Log" button.

**Done when:** every entity's component makeup is editable from the
Inspector alone, no invisible scratch save path, and every log message is
visible on screen.

---

## Phase 7 — Asset awareness

- [x] Assets panel lists known texture/animation paths, derived from
      registry usage (not a filesystem scan — tried and discarded two
      scan-based designs first).
- [x] "Load Asset..." imports a path via a mount picker + native dialog,
      for assets an empty scene has no entity to derive from yet.
- [x] Scene load registers its asset paths so they persist independent of
      whether anything currently references them.
- [x] Clicking an entry opens an Asset Inspector (path, size, dimensions,
      thumbnail preview).
- [x] Sprite Add-Component requires picking a known texture up front rather
      than starting blank.
- [x] Always-on VFS panel: lists/adds mounts, flags any root the current
      scene needs that isn't mounted.
- [x] Re-mounting an already-bound name replaces it instead of duplicating.
- [x] No mount is ever auto-created; Open resolves its file via a private
      root that's unmounted again immediately after.

**Done when:** authoring a new entity's visuals doesn't require knowing
asset filenames by memory.

---

## Phase 8 — Editor session persistence (`.asges`)

**Goal:** reopening the editor on a project already being worked on
restores mounts, known assets, and the active scene in one step.

- [x] `.asges` format: plain TOML through the existing `asge::toml`
      machinery — mounts, known texture/animation paths, current scene path.
- [x] "Save Session..." / "Open Session..." in the File menu, via the same
      native-dialog plumbing as Save/Open Scene.
- [x] Save writes every current mount, known asset path, and the active
      scene path.
- [x] Open replaces the whole working state outright: mounts, assets, then
      the scene.
- [x] A mount whose directory no longer exists is skipped with a logged
      warning rather than failing the whole load.

**Done when:** Save Session then Open Session round-trips mounts, the
active scene, and every known asset exactly, verified manually including on
the Linux path.

---

## Phase 9 — Viewport navigation & window ergonomics

**Goal:** a level bigger than the editor window is still fully reachable,
and the editor's own window size stops being confused with the target
game's window size.

- [x] Resizable editor window (opt-in `VideoSystem::Initialize` parameter,
      default off for every other consumer). The viewport is re-derived
      from the live window size every frame rather than off
      `SDL_EVENT_WINDOW_RESIZED`'s own payload, which proved to lag the
      renderer's actual output size during a live drag-resize or maximize.
- [x] Camera pan (middle-mouse-drag) and zoom-to-cursor (scroll wheel,
      clamped 0.1–10×), writing into the shared `video::Camera`; a
      "Restore View" button resets to origin/1×.
- [x] Two preview overlays: `DrawGameWindowPreview` (one letterboxed box,
      anchored at world origin, for the configured target resolution) and
      `DrawCameraOverlays` (one box + center marker per entity carrying a
      `Camera` component, mirroring `CameraSystem`'s real centering math).
      Surfaced and fixed a genuine engine bug along the way: `CameraSystem`
      centered on `Transform`'s top-left corner instead of a Sprite's
      visual middle — it now follows `SpriteGetDstRect`'s center when one
      resolves (`RenderSystem.cpp`, with new `CameraSystemTest` coverage).
- [x] View menu (Grid / Game Window) opening modal dialogs with
      Apply/Close, replacing the fields that used to sit in the Scene
      panel. Three grouped, always-on-top HUD panels (mouse position;
      Grid/Game Window readout; Restore View) anchored together at
      top-center. Grid spacing and target window size round-trip through
      `.asges`'s new `[View]` table.
- [x] Fixed a pre-existing bug this surfaced: every edge-anchored panel
      (Assets, VFS, Scene, Entities, Inspector) used `ImGuiCond_FirstUseEver`
      for position, which only applies once — none actually tracked the
      window edge across a resize despite recomputing the target position
      every frame. Switched to `ImGuiCond_Always`, matching the one
      existing precedent (`ConsolePanel`'s bottom-edge anchor).
- [x] Disabled ImGui's `imgui.ini` (`IniFilename = nullptr`) — it was
      silently overriding every `FirstUseEver` layout hint after the first
      launch.

**Done when:** a level larger than the editor window is fully reachable by
panning/zooming, resizing the window never distorts the view or drifts
anchored panels, and the target game's actual window is previewable at a
glance.

---

## Phase 10 — Asset path dropdowns & resolver correctness

**Goal:** an asset-owning field is always picked from what's actually known
to be loaded, never hand-typed, and changing or clearing that pick actually
takes effect immediately.

- [x] Sprite/Animation/AudioSource path fields are dropdowns
      (`DrawAssetPathCombo`) restricted to known asset paths plus "None",
      pre-selecting the component's existing value. Audio gained its own
      known-paths tracking, previously unexposed by the Assets panel.
- [x] The resolve-staleness fix this phase was written to address turned
      out already shipped upstream (v0.8.4's `Resolver<T>` re-resolve/clear
      tracking) — no engine change was needed for this phase.
- [x] A changed dropdown selection now propagates through the same
      `componentsChanged` → `ResolveAssets` plumbing the "x" removal button
      already used, instead of never firing or re-resolving every keystroke.

**Done when:** every asset field is picked from a dropdown, a scene's
existing paths show pre-selected, and a changed selection takes effect
immediately.

---

## Phase 11 — ASGE Project, Session, and Multi-Scene Management

**Goal:** split the old single-scene `.asges` "session" into a durable
Project (mounts, assets, view settings, scene list) and a lightweight,
auto-saved Session (which project/scene is currently open), plus real
multi-scene switching via a Scene selector.

- [x] `.asgeproject` replaces `.asges`: mounts (`[[Mount]]`), known
      texture/animation/audio paths and the scene-file list as flat
      `SetArray`/`GetArray<string>` lists (simpler than `.asges`'s
      array-of-tables, once a flat-list TOML helper turned out to already
      exist), and a `[View]` table (grid spacing, target window size).
- [x] Saving a project (`Save`/`Save As`) touches only these project-level
      fields, never a scene file, even a dirty one.
- [x] `asge.session` (at `SDL_GetBasePath()`, autosaved every 30s and once
      more on clean exit): the active project path and active scene path,
      auto-resumed at startup if present. Deliberately doesn't track panel
      collapse-state or the log buffer (nothing already did, and
      re-serializing logs every autosave is low-value) -- flagged with a
      `ponytail:` comment rather than a silent cut.
- [x] "Save Session"/"Open Session" removed from the File menu.
- [x] File menu rebuilt: `New > Create a Project.../Create a Scene...`,
      `Save`/`Save As...` (project), `Save Scene`, `Open...` (project),
      `Open Scene...` -- each disabled without an active project/scene,
      the same rule extended to the View menu's Grid/Game Window items and
      the Assets/VFS/Entities panels' own Load Asset/Add mount/Create
      Entity buttons.
- [x] Create a Project modal: name (placeholder "New Project"), folder
      picker, grid size, game window size -- writes `<Folder>/<Name>
      .asgeproject` and now also auto-creates and activates one starter
      scene, "Empty Scene" (a project never starts with zero scenes).
- [x] Creating a new project first saves whatever was open (project file,
      plus its active scene only if dirty -- not an unconditional re-save
      of every scene), then fully clears the editor (unload + evict every
      cached scene, every mount, every known asset) before proceeding.
- [x] Create a Scene modal, active only with an open project; placeholder
      `Scene #i` (i = current scene count), used as the real name if left
      blank.
- [x] A new scene is added to the project's list and empty-saved at
      `<Project Folder>/<Name>.asgescene` via `SceneManager`'s own
      `UnloadScene`/`RenameActiveScene`/`SaveScene` pattern, then made
      active.
- [x] Per-scene unsaved/saved tracking: every `DrawInspector` reports
      whether it changed anything, feeding a signal kept deliberately
      separate from the narrower `ResolveAssets` trigger -- a continuously-
      dragged field marks the scene dirty every frame without re-triggering
      asset resolution that often. The Scene panel shows and can rename the
      active scene, which `std::filesystem::rename`s the real file (not a
      copy) and keeps `SceneManager`'s own identity in sync.
- [x] Switching (or creating) a scene saves the outgoing one first if
      dirty. Surfaced a real bug along the way: `SceneManager` keeps one
      shared `Registry` for every scene it's ever loaded, so a naive switch
      left the previous scene's entities resident and still rendering/
      listed/pickable alongside the new one. Fixed by evicting the outgoing
      scene on every switch -- correct, at the cost of the instant re-visit
      `SceneManager`'s own cache would otherwise give; filed
      [#109](https://github.com/lmriccardo/a-simple-game-engine/issues/109)
      for a proper suspend/resume fix that would restore that without the
      bleed.
- [x] Save As copies every scene file to the new folder -- the active
      scene (the only one that can have live unsaved edits) is re-saved
      straight to its new path; every other scene's already-current file
      is `asge::filesystem::Copy`'d.
- [x] Title bar reads "ASGE Editor - <Project Name>" with an active
      project, plain "ASGE Editor" otherwise.
- [x] A "Project: <name> Scene: [selector] ●" HUD panel, prepended ahead
      of the mouse-position HUD; the dot shows only while the active scene
      is dirty. This panel and the right-edge Scene/Entities/Inspector
      panels shared a stale-flag bug where a mid-frame project swap (e.g.
      Create a Project's own button) left them reading the OLD project's
      now-invalid state -- fixed by recomputing fresh right before each is
      drawn instead of reusing a frame-start snapshot. Separately, an
      earlier pass at edge-anchoring those same panels forced their
      position every frame, which fought the user's own dragging entirely
      -- fixed to re-snap only on an actual resize.

**Done when:** a project can be saved and loaded, the session auto-saves
and auto-resumes, and scenes can be switched, created, and renamed without
errors or cross-scene bleed.

## Phase 12 - Additional Utilities

- [x] Audio preview in the Asset Inspector: Duration and Size (KB) plus
      working Play/Pause and Rewind buttons, drawn as small transport-icon
      shapes (`ImDrawList` triangle/bars, no icon font added) rather than
      text. Playback goes through a dedicated `AudioStream` from a new
      editor-owned `AudioDevice` (Phase 12's first real audio dependency),
      independent of any entity's own `AudioSource`/`AudioSystem` — Pause/
      Resume uses SDL3's `SDL_PauseAudioStreamDevice`/
      `SDL_ResumeAudioStreamDevice` so pausing preserves stream position,
      unlike a full stop/replay.

- [x] `PathFollow` waypoints are authored from the viewport via a "Select
      Waypoints"/"End Selection" toggle (`WaypointEditState`): click to add,
      drag an existing point to move it, right-click to remove, `ESC` to
      discard the whole session. Waypoints stay visible as drop/pin markers
      once selection ends, and outside edit mode a live Catmull-Rom curve
      (sampled at `PathFollow::m_Resolution` per segment) overlays the
      straight point-to-point lines. Also added
      `asge::game::components::RebuildPath(PathFollow&)` to the engine
      (tested) and call it at every waypoint/resolution mutation, fixing a
      real bug where `asset::Resolver<PathFollow>`'s build-once `m_Path`
      went stale the moment the editor changed waypoints after load.

- [x] Waypoint authoring ported to the engine's `Path` + `PathFollow` split.
      "Create Path" (Entities panel) makes a route entity with a `Transform`
      and a `Path` (waypoints `(0,0)`/`(100,0)`); "Select Waypoints" now edits
      that `Path`. Waypoints are stored local to the route's `Transform` and
      drawn/picked in world space through it (`PathLocalToWorld`/
      `PathWorldToLocal`, rotation and scale included); waypoint 0 is locked
      to the route origin (ringed, not draggable or removable); dragging
      follows the cursor in world space instead of accumulating deltas;
      `RebuildPath` runs on every edit. The `PathFollow` section edits speed,
      offsets and align-rotation and warns when the parent is missing or has
      no `Path`.

- [x] Waypoint snapping and numeric edit: holding `Shift` while placing/
      dragging locks the point to the previous point's X or Y (whichever is
      closer to the cursor); a "Snap to grid" checkbox (kept across
      sessions of the mode) snaps to the grid spacing first. The selected
      waypoint (viewport click or list row, red ring) has a `Position` X/Y
      field, disabled for waypoint 0. Both are only available while "Select
      Waypoints" is active; snaps use world axes, so a rotated route's
      "horizontal" is the screen's.

- [x] Follower ghost preview and snap-to-start. With a route selected, each
      child that has a `PathFollow` and a resolved `Sprite` is drawn as a
      translucent ghost (`DrawPathFollowerGhosts`) at the path start (green)
      and at a "Preview" slider position (white, 0..1 of the path length,
      kept across waypoint-mode sessions), using the sprite's real size and
      source rect, the follower's offsets and the tangent rotation when
      aligned, all through the route's `Transform`, so the body can be
      checked against the line. `SamplePathPose` mirrors what
      `PathFollowingSystem` writes. Reparenting a follower under a route in
      the Entities tree snaps its `Transform` onto the path start and resets
      its progress. Adding `PathFollow` to an entity that is already a child
      does not snap it.

- [x] `CTRL+S` saves the current open scene, `CTRL+P` saves the current
      ASGE project — `saveActiveSceneNow`/`saveProjectNow` lambdas shared
      between the keyboard shortcuts and the File menu's existing
      Save/Save Scene items (which now also show the shortcut hint), so
      there's one save path for each rather than two copies drifting apart.

- [x] Collider's Inspector section gained a "Collider Shape" dropdown
      (Rect/Circle, default Rect) above the existing dimension fields,
      Resolution/Layer/Mask unchanged below. Switching shapes caches each
      one's own last dimensions per entity so a Rect ↔ Circle round trip
      restores them. `Draw Collider` (next to `Reset Collider`) enters a
      one-shot viewport drag — mouse-down anchors the shape, dragging grows
      it live, mouse-up commits and exits, `ESC` restores the pre-draw
      shape — mutating the live `Collider` component directly so the
      existing `DrawColliderOverlays` shows it updating with no new preview
      code needed.

- [x] In-editor spritesheet slicing: a texture's Asset Inspector gets a
      "Create Clip" button opening a modal (bigger thumbnail with a live
      grid overlay, Rows/Columns, computed cell size, Cancel/Apply) that
      writes `<image>_clip.toml` next to the texture, then registers and
      selects it as a new animation clip. A clip records which texture it
      slices (`m_OriginAsset`), so a texture with one already shows "Open
      Clip" instead, and importing a `.toml` that doesn't identify its
      texture is rejected. An animation clip's own Asset Inspector preview
      shows its path/size, every `FrameTable` field, and a live cycling
      preview of its sliced frames.

## Phase 13 - Entities Hierarchy

**Goal**: From the merge with branch `mils/0.9.0-ui-framework` there have
have been introduced the concept of Entity hierarchy, using the `Hierarchy`
component and the concept of *disabled* entities using the `Disable` marker.
I would like to add those concepts into the ASGE Editor.

- [x] The Entities panel is now a `Hierarchy`-aware tree instead of a flat
      list: root entities (no `Hierarchy`, or one with no parent) at the top
      level, each one's children nested underneath via
      `ecs::components::ForEachChild`, with collapsible arrows per subtree —
      no `Hierarchy` component itself shown in the Entity inspector.

- [x] The Inspector panel shows a read-only `Parent: <name>` line above the
      Duplicate/Delete buttons whenever the selected entity has one.

- [x] Right-clicking an entity row opens a context menu with `New Child`
      (creates a new entity with only a `Transform`, attached as that row's
      child), `Detach` (disabled on a root row — detaches a child, making it
      a new root), and `Remove` (destroys the entity; if it has children,
      the whole subtree goes with it).

- [x] Dragging one entity row onto another reparents the dragged one under
      the drop target. Cycle prevention (dropping an entity onto its own
      descendant, or onto itself) isn't duplicated in the UI — it's already
      guaranteed by `AttachChild` itself, which no-ops those cases.

      Reparenting/detaching goes through the `asge::game::components`
      wrappers around `AttachChild`/`DetachChild`, not the bare
      `asge::ecs::components` ones — the wrappers also flag the moved
      entity's `Transform::m_Dirty`, which is what makes
      `TransformPropagationSystem` recompute its `m_World*` under the new
      parent (or as a fresh root) on the very next frame.

## Phase 14 - RenderInfo Component and Create/Attach-To entity from Asset

**Goal**: In the same merge as before I have also introduced `RenderInfo`
component, which is used to driver rendering information like Y sorting,
screen space, and other dets. This new component should be attached
automatically to an entity whenever a `Sprite` texture or any other
renderable component is added, but only once. 

- [x] Every path that attaches a Sprite (Inspector's Add Component, and the
      new Create Entity/Attach To below) also does
      `Registry::GetOrAddComponent<RenderInfo>`, so it gets a default
      `RenderInfo` once and only once. `RenderInfo` also got its own
      Inspector section (Layer/Y-Sort/Screen Space/Inherit Sort From
      Parent/Local Order), so it's actually editable. A scene loaded with a
      Sprite but no `RenderInfo` (a pre-existing file) gets one attached and
      the scene is re-saved right away.

- [x] Right-clicking a texture/animation/audio row in the Assets panel opens
      `Create Entity`/`Attach To` (both disabled without an active
      project); `Attach To` opens a submenu listing every entity by name.
      Both attach the row's corresponding component (Sprite/Animation/
      AudioSource, pointed at that asset) via a shared
      `AttachAssetComponent`, differing only in whether the entity is
      freshly created.

- [x] `Create Clip` moved from the Asset Inspector's inline button to a
      texture row's own context menu entry -- picking it selects the
      texture and opens the same slicer modal (or jumps to the clip
      already associated with it, if one exists).

## Phase 15 - Disabled Entities

**Goal**: Some entities can be disabled or enabled at runtime using the new
`asge::ecs::markers::Disable` component and the `asge::ecs::Registry::DisableEntity`
function. If the entity is a subtree root in the Hierarchy, then also all of 
its children are disabled as well recursively. 

- [x] A `Disable` checkbox sits at the top of the Inspector panel, bound to
      the selected entity's own `Disable` marker -- checking it calls
      `Registry::DisableEntity`, unchecking removes the marker. Disabling a
      subtree root needs no extra recursion of its own: `Registry::
      IsDisabled` already walks up through `Hierarchy::m_Parent`, so one
      marker on the root is all every descendant needs to already read as
      disabled. An entity disabled only because an ancestor is (not itself)
      shows an "(inherited from parent)" hint next to the unchecked box.

- [x] The viewport's Collider/Camera overlays and the selected entity's
      PathFollow waypoint overlay all skip a `Registry::IsDisabled()`
      entity, so a disabled entity's gizmos stop showing along with
      everything else about it.

- [x] The Entities tree shows a small hand-drawn closed-eye icon (no icon
      font in this project) on a disabled entity's own row, and on every
      ancestor up to the outer root when a descendant anywhere in its
      subtree is disabled -- so a disabled entity stays visible from the
      tree even while its row is collapsed away.

## Phase 16 - UI Labels and Buttons

**Goals**: This phase will adds simple UI elements like `UIButton` and
`UILabel` to the editor to build HUDs and generic UIs for a game.

- [x] Entities panel gained `Create UI Element` (disabled without a project,
      like `Create Entity`) opening a `Type Selection` modal (Button/Label),
      then a `Creation` modal (name, position, screen space, size/auto-size,
      text/font/align/color, plus a Button's enabled flag and state colors)
      -- `Back`/`Discard`/`Create`, navigable both ways. Built exclusively
      through `UI::CreateButton`/`CreateLabel` (`src/ASGE/Game/UI.hpp`),
      never the generic Add/Remove Component control: `UIButton`/`UIRect`/
      `Interactable`/`UILabel` are deliberately absent from
      `kComponentEntries`, since a widget is a bundle those functions
      assemble together, not something addable piecemeal.

- [x] `GetEntityLabel`'s fallback is type-aware: `Button #N`/`Label #N` for
      an unnamed `UIButton`/`UILabel` entity, `Entity #N` otherwise.

- [x] Follow-up: `UIRect`/`Interactable`/`UIButton`/`UILabel` each got their
      own Inspector section -- view/edit only, no "x" remove, since a
      widget's components aren't removable piecemeal either.

- [x] Follow-up: Font joined Texture/Animation/Audio as a tracked, loadable
      asset -- a "Fonts" section in the Assets panel, `.ttf` recognized by
      "Load Asset...", known paths persisted in `.asgeproject`, and both the
      Creation modal's and Inspector's Font Path fields are the same
      dropdown the other three already use.

- [x] Follow-up: fixed two real bugs surfaced along the way -- Create UI
      Element never called `ResolveAssets`, so a freshly-created label's font
      never resolved; and `UILabel::m_AutoSize` was never actually wired up,
      so an auto-sized label's `UIRect` stayed `{0,0}` forever (`RenderSystem`
      now writes the measured text size into it every frame).

- [x] Follow-up: screen-space content only drew/interacted correctly at the
      editor camera's origin/1x default. Added `resources::ScreenSpaceCamera`,
      an optional override `RenderSystem` uses for its screen-space camera
      swap (absent by default -- a real game is unaffected); the editor sets
      it to its own live pan/zoom camera every frame, so screen-space content
      now draws, picks, drags, and gizmos consistently as that camera moves.

- [x] Font asset preview shows a sample rendered string, laid out with the
      same per-glyph advance/bearing math `SDLRenderer::DrawString` uses,
      drawn via `ImGui::AddImage` against the font's own atlas texture (same
      approach the texture/animation previews already use, since this panel
      has no scene camera of its own to draw through).

- [x] Font pixel size changes now actually re-resolve -- `AssetManager::GetFont`
      caches by `(path, pixel height)`, but `Resolver<UILabel>` only compared
      the resolved *path*, so a size-only edit left `m_Font`/`m_Texture`
      pointing at the old-size atlas. Added `UILabel::m_ResolvedFontPixelHeight`,
      checked alongside the path; the Inspector's Font Size field now reports
      a change too, so `ResolveAssets` actually runs.

## Phase 17 - Additional UI ( Checkboxes, Sliders and Panels )

**Goal**: Add to the editor new UI elements like `UICheckbox`, `UISlider`
and `UIPanel`. Renders UI elements according to the Panel Layout.

- [x] `Create UI Element`'s Type Selection modal gained Checkbox, Slider and
      Panel, each with its own Creation fields (Checkbox: box/check colors and
      checked; Slider: min/max/value, track and thumb colors; Panel: background,
      border, margin/padding/spacing and a Grid/VStack/HStack/Absolute layout
      with its rows/columns). Built through `UI::CreateCheckbox`/`CreateSlider`/
      `CreatePanel` like Phase 16's widgets, never the generic Add Component
      control. `UICheckbox`/`UISlider`/`UIPanel` got view/edit-only Inspector
      sections and type-aware `Checkbox #N`/`Slider #N`/`Panel #N` labels.

- [x] Every Creation modal gained a Panel Parent section -- a combo of the
      scene's existing panels (`(none)` by default, a Panel itself included so
      panels can nest) that `AttachChild`s the new widget to the chosen one.

- [x] The editor now runs `UILayoutSystem` ahead of `TransformPropagationSystem`
      every frame, so children of a non-Absolute panel are placed and sized in
      the viewport as they would be in a game. A child of such a panel has its
      position (and size, unless its `UILayoutItem` says otherwise) re-derived
      each frame, so dragging it or editing its Transform doesn't stick.

- [x] `UILayoutItem` (per-child fill/align inside a panel slot) is the one Phase
      17 component that *is* in `kComponentEntries`, so it can be added or
      removed from any entity, since a child can be attached to a panel after
      it was created.

## Phase 18 - Bottom Panel: Mountpoints, Asset Explorer and Log

**Goal**: Replace the floating Assets and Virtual
File System windows with one bottom panel shared with the Log, so assets are
browsed like files on disk.

- [x] `BottomPanel` owns one borderless window anchored flush to the bottom and
      both side edges, split into Mounts | Asset explorer | Log columns by
      draggable splitters, with a user-draggable height. A header arrow button
      minimizes it to the header row (there is no title bar, so ImGui's own
      collapse arrow is unused). The Assets, VFS and Log panels lost their
      `Begin`/`End` and became `Draw...Contents` functions drawn into child
      regions. Restoring after a minimize applies the saved height once --
      the window keeps its minimized size otherwise (the size hint is only
      first-use) and the panel read that back as its own height.

- [x] The VFS column is a list of mountpoints, one equally tall selectable row
      per virtual root; a root mapped to several real directories is still one
      row. Selecting one sets `AssetExplorerState::m_Root`. Unmount (per real
      directory), `Set...` for roots a scene uses but nothing mounts, and
      `+ Add mount` are kept, as a right-click menu, a yellow row and a popup.

- [x] The asset column is a file explorer for the selected mountpoint, one
      folder at a time (`ListFolder` in `AssetTree`, replacing `BuildAssetTree`).
      Items are an icon with their name under it; folders open on click, and
      an up button plus clickable path crumbs lead back to the mountpoint.
      Textures show a thumbnail, loaded only while their cell is on screen and
      retried every 120 frames after a failure (a missing mount would
      otherwise re-read the file every frame); animations, audio clips and
      fonts get icons drawn with `ImDrawList`, since the editor has no icon font.

- [x] Clicking a file still opens the existing floating Asset Inspector, so the
      sprite info/thumbnail and the animation, audio and font previews are
      unchanged. The row context menu is unchanged too, except the per-row `x`
      became `Remove from list` (only for hand-imported assets).

## Phase 19 - Animation Graph and Clip Set Editing

**Goal**: Author the engine's animation assets (`.animsm` state machines and
`.animset` clip sets) in the editor, and drive an entity's `Animator` by hand
to check them, instead of writing the XML by hand.

- [x] The Animator inspector picks its clip set from the loaded clip sets
      instead of a typed path; its state and frame are shown read-only.

- [x] The asset explorer's `Add` button opens a menu: `Load Asset` (as before,
      now also taking `.animsm` and `.animset`) and `Create` with `Animation
      Graph` and `Animation Clip Set` (for a loaded machine). Machines and clip
      sets are a tracked asset kind: they open on double-click or `Open in ...`
      from the row menu, are saved with the project (`StateMachines`,
      `ClipSets`), and every asset kind has `Reload Asset`
      (`AssetManager::ReloadAsset`, which also un-resolves the animators that
      use the file).

- [x] The Animation Graph window shows a machine as a node graph: draggable
      state boxes, arrows for transitions labelled with trigger, `@end` and
      flags, and a side column for the initial state, the flag/trigger/clip
      lists and the selected state and its transitions. Renaming or deleting a
      flag, trigger, clip or state updates everything that refers to it.
      The editor keeps its own plain model of the file (`AnimGraph`); the
      engine's loader is the only validator, run on every edit with its error
      shown inline, and a machine it rejects is never written. Box positions
      are saved next to the machine in a `.layout` file the engine never reads.

- [x] The Animation Clip Set window binds each clip the picked machine declares
      to a loaded frame table and a frame duration, flags clips the machine no
      longer declares, and validates and saves the same way.

- [x] A `Preview` toggle in the graph window runs `AnimatorSystem` in the
      viewport (it never runs while editing otherwise). The selected entity's
      current state is outlined in the graph, with its frame and status, a
      checkbox per flag and a button per trigger. Turning the preview off
      restores every Animator's runtime state and every Sprite's source rect.

- [x] A clip can bind up to 8 directional variants, one per direction clockwise
      from north. The clip set window has a directions combo per clip and one
      frame table dropdown per variant, labelled with its compass name or
      bearing; the editor model reads and writes the `<Variant>` form (a single
      variant stays a `path` attribute). The graph's Live section shows the
      Animator's heading and variant and has buttons that face it N to NW, so
      each direction can be checked in the preview.

- [ ] Scenes saved with the removed `[Animation]` component load as `[Animator]`.

## Phase 20 - Scene Prefabs

**Goal**: Make a reusable entity template (a root entity with its children) in
the editor, spawn it into a scene, and edit it, on top of the engine's scene
prefabs (`ScenePrefab`, `SceneSerializer::SavePrefab` / `Instantiate`).

- [x] The Inspector's `Save as Prefab` button writes the selected entity and
      its children to a `.asgeprefab` file through a save dialog that starts in
      the first mount. The file joins the asset list.

- [x] Prefabs are a tracked asset kind with their own icon: saved with the
      project (`Prefabs`), accepted by `Load Asset`, and given `Reload Asset`
      like every other kind. Their row menu has `Instantiate`, which spawns an
      independent copy into the active scene at the prefab's own position, tags
      it with the scene id and selects its root.

- [x] `Edit Prefab` (row menu or double-click) opens a modal with the prefab's
      entity tree, an inspector for the selected entity and `Add Child`. The
      prefab is edited in a private registry, so the scene is untouched until
      `Save` rewrites the file, reloads the asset and closes the modal; `Cancel`
      discards the edits. The root cannot be deleted and there is no detach or
      reparent, so a prefab always keeps exactly one root. Existing instances
      are copies and keep their old data. The Inspector draws into the modal
      through an `inEmbedded` flag instead of its docked window.

## Phase 21 - Docked Entities and Inspector Panels

**Goal**: Dock the Entities panel to the left edge and the Inspector to the
right, both stopping at the top of the bottom panel and resizable in width
only, drawn as overlays on top of the full-window scene. The
floating Scene panel moves into a `View > Scene` submenu. Plan:
[`docs/plans/editor-docked-entities-inspector.md`](../plans/editor-docked-entities-inspector.md).

- [x] Entities docked left, Inspector docked right: no move or collapse, width
      only, never narrow enough to truncate a label or squeeze the space
      between them. Widths live in a `DockLayout` owned by `main`; the
      Inspector keeps a fixed label column sized to its longest label, so a
      narrow panel shrinks widgets instead of hiding labels, and stays open
      with "No entity selected". Fields that forced a full-row width
      (Crop's Source XY/WH, Blend, multiline text) had to drop it, or their
      labels were pushed past the panel edge.
- [x] The panels are overlays on the full-window scene, so resizing them never
      moves it; the top HUD row is centered between them. A first attempt
      shrank the render viewport to the central rect, which made the scene
      shift whenever a panel was resized.
- [x] `View > Scene` holds the entity count, Rename, Set Main and Delete.
      Rename and Delete open top-level modals from flags set in the menu, as
      an `InputText` inside a menu loses its commit when the menu closes.

## Phase 22 - Preferences and Layout Persistence

**Goal**: The editor remembers how it looks and behaves across launches,
independently of any project, and exposes the few preferences worth
changing: UI scale, theme, autosave interval, keyboard shortcuts, and a
recent-projects list. Plan:
[`docs/plans/editor-preferences-and-saving.md`](../plans/editor-preferences-and-saving.md).

- [x] `asge.prefs` (TOML) next to `asge.session`, read/written by
      `LoadEditorPrefs`/`SaveEditorPrefs` in `editor/EditorPrefs.{hpp,cpp}`.
      Kept separate from the session so deleting one never resets the
      other. Missing keys keep their default, values are clamped, and a
      broken file only logs a warning. `imgui.ini` stays off.
- [x] Main window size, position and maximized state restored on launch; a
      position no longer on any connected display is dropped so SDL centers
      the window. Size and position are not captured while maximized, so
      un-maximizing restores the previous size.
- [x] Docked panel widths and the bottom panel's height, minimized state and
      column widths are saved. The bottom panel keeps its layout internally
      behind `Get/SetBottomPanelLayout`, since the docked panels in
      `Inspector.cpp` also read its height.
- [x] Saved on the session autosave timer (now `AutosaveSeconds`), on exit,
      and right after Preferences > Apply, a toolchain switch, or opening a
      project. The toolchain choice moved in from `toolchain.txt`, which is
      migrated once and deleted.
- [x] `File > Preferences...`: UI scale and theme (style rebuilt from
      defaults so scaling never compounds), autosave interval, read-only
      toolchain, and Reset Layout, which applies immediately.
- [x] Rebindable shortcuts for Save Scene, Save Project, Compile, Run and
      Compile and Run, stored as text (`"Ctrl+Shift+S"`). Modifiers match
      exactly so `F5` and `Ctrl+F5` stay distinct; menu hints show the live
      binding and duplicate bindings are flagged in the dialog.
- [x] `File > Open Recent` lists the last 10 projects (created, opened or
      resumed) and opens them through the same path as `File > Open...`;
      projects missing on disk are disabled.

## Phase 23 - More Keybindings

**Goal**: Keyboard shortcuts for the most used editor actions beyond saving
and building: file commands, entity and group creation and editing, the
viewport camera and panel toggles, all rebindable from Preferences. Plan:
[`docs/plans/editor-keybindings.md`](../plans/editor-keybindings.md).

- [x] 23 new `EditorAction`s with defaults (`Ctrl+N/O`, `Ctrl+E/U/L/G`,
      `Ctrl+D`, `Delete`, `Esc`, `Home`, `F`, `Ctrl+=/-`, `Ctrl+J`,
      `Ctrl+Shift+B`, ...); Detach, Save as Prefab and Collapse All ship
      unbound. Older `asge.prefs` files pick up the defaults.
- [x] No shortcut fires while a popup or menu is open; bare keys (no
      Ctrl/Alt) also stay out of text fields, so `Delete` in a name field
      never deletes the entity.
- [x] Entity and group shortcuts are folded into the panels' own results, so
      they run the same code as the buttons and context menu. `Delete` goes
      through the tree's Remove, which takes the whole subtree.
- [x] View menu gains Reset View, Frame Selected, Zoom In/Out and a Bottom
      Panel toggle; File menu items and Build Output show their bindings.

## Phase 24 - Scene Kinds and Layers

**Goal**: Every scene has a kind chosen when it is created, and the C++
project generated from the editor follows it: a screen is a state, an overlay
is a pushed state that pauses the screen below, and a layer (HUD, minimap) is
attached to the screens that show it. Plan:
[`docs/plans/06.2-additive-scenes-editor-and-codegen.md`](../plans/06.2-additive-scenes-editor-and-codegen.md).

- [x] `Create a Scene` asks for the kind (Screen, Overlay, Layer) with a hint
      for each; `Scene > Kind` changes it later. The kind is stored in the
      `.asgeproject` and a change updates the C++ project.
- [x] The generated project has a state per screen, an overlay state per
      overlay (loads its scene next to the screen's, pauses and draws over
      it) and a controller class per layer.
- [x] `Scene > Layers` attaches a layer to the active screen and previews it
      read-only; the preview follows the active screen. Attachments are stored
      per screen (`[[ScreenLayers]]`) and the generated `Game.cpp` adds them,
      so a screen needs no hand-written load, update or unload calls.

## Phase 25 - UI Widget Styling and States

**Goal**: Style UI widgets with sprites and give buttons and checkboxes a
look per interaction state, all authored in the editor: nine-sliced
backgrounds, per-side panel insets, per-state sprites, and a progress bar
that can be created like every other widget.

- [x] `Create UI Element` gained Progress Bar (fill direction, range, start,
      step, colours), built through `UI::CreateProgressBar`, and
      `UIProgressBar` got an Inspector section whose Preview slider shows the
      fill without play mode.
- [x] Sprite's Inspector section gained Nine-slice margins, clamped to leave
      one pixel of centre. A Sprite on a widget now draws into its `UIRect`
      and replaces only the background fill.
- [x] `UIPanel` Margin and Padding are symmetric by default, with a
      `Per side` checkbox for left/right/top/bottom; older scenes load into
      both sides.
- [x] `UIStateAppearance` Inspector section: per state (and per checked state
      of a checkbox) an Override with a sprite mode (base, texture path or
      crop), tint, text colour and text offset, plus a warning for crop
      states on an entity whose `Animator` drives the crop.
- [x] `Pick Crops...` panel: the sheet once, a list of states beside it, drag
      to assign each state's crop with optional auto-advance. It shares
      `DrawRectCanvas` with the Sprite's own crop picker.
- [x] A `Preview` selector shows a state in the viewport without play mode.
      It is undone before every scene save so an override is never written
      out as the widget's own look.

## Phase 26 - Navigation Authoring and Preview

**Goal**: Author a scene's navigation data in the editor and see how an agent
would move over it, without running the game.

- [x] `NavArea` and `NavObstacle` are edited in the Inspector, and a `NavArea`
      can be fitted to the game window, a sprite or an image.
- [x] `View > NavGrid Preview` bakes the scene's grid live, with a checkbox per
      collision layer choosing what blocks.
- [x] `Simulate path`: click a start and a goal to draw the A* route for the
      chosen layer mask and agent radius, or see why there is none.
- [x] A `Heuristic` combo (Octile, Manhattan, Chebyshev, Euclidean) and an
      optional shading of the expanded cells, with their count, to compare them.
      Manhattan overestimates on 8-way grids, so its routes can be longer.

## Explicitly deferred — do not build until a concrete need forces it

Consistent with "no speculative abstraction, no second consumer, no
justification": these are known future wants, not phase-0 requirements.

- Undo/redo
- Multi-select / box-select
- Any generic reflection/serialization-schema-export mechanism replacing
  the hand-written `Serializer<T>` / `DrawInspector` pairing
- SDL_GPU backend for the editor (stay on `imgui_impl_sdlrenderer3` until
  the engine's own SDL_GPU migration is actually underway)

---

## Working notes for whoever (Claude) picks this up mid-roadmap

- Each phase should be raised as its own working session/PR — don't jump
  ahead to Phase 3 machinery while Phase 2's round trip is still unverified.
- Every new editable component type is one `DrawInspector` function next to
  its `Serializer<T>` specialization, not a change to a generic system.
- The editor never gains knowledge of `IGameState`/`Game<TStateId>` — if a
  task seems to require that, it's probably solving the wrong problem.
- If the raw `SDL_Renderer*` accessor added in Phase 0 wants to become a
  bigger seam (e.g. for SDL_GPU), that's a signal to revisit, not a
  reason to over-abstract now.
