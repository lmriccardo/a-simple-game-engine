# Plan — Editor: More Keybindings

Vikunja: ASGE › Editor #14 *"Editor: More keybindings"*. Only Save Scene,
Save Project, Compile, Run and Compile and Run have shortcuts today. Add
rebindable shortcuts for the actions people use most.

## What exists

- `EditorAction` enum + `EditorPrefs::m_Keys` defaults (`editor/EditorPrefs.hpp`).
- `[Keybindings]` table in `asge.prefs`, looked up by `EditorActionName`, so
  a new action just gets its default when an older prefs file lacks it.
- Preferences modal lists every action, rebinds, clears, flags conflicts
  (`main.cpp:~1963`). Menu items show `keyHint(action)`.
- Dispatch: `boundAction(event.key)` switch in the event loop (`main.cpp:~1076`).
  It does **not** check `WantTextInput` or open popups; fine for Ctrl combos,
  not for bare keys.
- Esc already cancels Select Waypoints / Draw Collider modes (earlier
  branches of the same `if` chain, so they keep priority).

## Proposed bindings

Existing (unchanged): Save Scene `Ctrl+S`, Save Project `Ctrl+P`,
Compile `F7`, Run `Ctrl+F5`, Compile and Run `F5`.

| Action | Default | Calls | Gate |
|---|---|---|---|
| New Scene | `Ctrl+N` | `openCreateSceneModal = true` | project open |
| New Project | `Ctrl+Shift+N` | `openCreateProjectModal = true` | — |
| Open Project | `Ctrl+O` | `openOpenProjectDialog = true` | — |
| Open Scene | `Ctrl+Shift+O` | `openOpenSceneDialog = true` | project open |
| Save Project As | `Ctrl+Shift+S` | `openSaveProjectAsDialog = true` | project open |
| Preferences | `Ctrl+,` | `openPrefsModal = true` | — |
| Create Entity | `Ctrl+E` | `entityListResult.m_CreateClicked` | project open |
| New Child | `Ctrl+Shift+E` | `HierarchyAction::NewChild` on selection | entity selected |
| Create UI Element | `Ctrl+U` | `m_CreateUIElementClicked` (opens the type popup) | project open |
| Create Path | `Ctrl+L` | `m_CreatePathClicked` | project open |
| Create Group | `Ctrl+G` | the panel's `createGroupClicked` (opens the name modal) | project open |
| Delete Entity | `Delete` | `HierarchyAction::Remove` on selection | entity selected, bare key |
| Duplicate Entity | `Ctrl+D` | `EntityAction::Duplicate` | entity selected |
| Detach from Parent | unbound | `HierarchyAction::Detach` on selection | entity selected |
| Save as Prefab | unbound | `EntityAction::SaveAsPrefab` | entity selected |
| Collapse All | unbound | the panel's Collapse All | — |
| Deselect | `Escape` | `selectedEntity = Null()` | bare key |
| Reset View | `Home` | same as the "Restore View" button | bare key |
| Zoom In / Zoom Out | `Ctrl+=` / `Ctrl+-` | `m_Zoom *= / /= 1.1`, clamped like the wheel | — |
| Frame Selected | `F` | center camera on the entity's world origin | entity selected, bare key |
| Toggle Build Output | `Ctrl+Shift+B` | `showBuildOutput = !showBuildOutput` | — |
| Toggle Bottom Panel | `Ctrl+J` | flip `BottomPanelLayout::m_Minimized` | — |

"Bare key" = no Ctrl/Alt modifier. Those must skip when
`ImGui::GetIO().WantTextInput` or any popup is open
(`ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)`), so `Delete` in a
name field or `Escape` in a modal never hits an entity.

## Steps

### 1. Extend the action list
`EditorPrefs.hpp`: append the new entries to `EditorAction` (before `Count`)
and their defaults to `m_Keys`; `EditorPrefs.cpp`: their names in
`EditorActionName`. Check `ParseKeyBinding`/`FormatKeyBinding` round-trip
`Delete`, `Home`, `Escape`, `,`, `=`, `-` (SDL key names; add to the existing
test if one covers parsing).

### 2. Guard bare keys
One check before the `boundAction` switch: if the binding has no Ctrl/Alt and
text input or a popup is active, skip it. One place, covers every action.

### 3. Entity actions: inject into the panel results
Every entity/group action already has a handler that runs off a panel result
(`entityListResult` `main.cpp:~2384`, `inspectorResult` `main.cpp:~2830`). The
key handler doesn't duplicate any of them: it sets one
`std::optional<EditorAction> pendingEntityKey`, and right after each panel
returns its result (make it non-`const`), the pending key is folded in:

- Create Entity / UI Element / Path → `m_CreateClicked` etc. `|= true`.
- New Child / Delete / Detach → `m_Action` + `m_Target = selectedEntity`, only
  when the panel itself reported `None`.
- Duplicate / Save as Prefab → `inspectorResult.m_Action`, same rule.
- Create Group / Collapse All live inside `DrawEntityListPanel`: pass one
  `EditorAction` request in, OR it with the button click there.

Delete goes through `HierarchyAction::Remove` (`DestroyEntityGraph`, removes
the subtree and clears a selection inside it), not the Inspector's
`EntityAction::Delete`, which destroys only the entity itself. Also clear
`draggingEntity`.

Not bound: Add Component (a combo + button, no single action), Move to
Group / Remove from Group (need a target group), group Rename/Delete (act on
a group, which can't be selected today).

### 4. Camera actions
Reset View / Zoom reuse the wheel-zoom code's clamp (`0.1`–`10`); zoom by key
anchors on the viewport center instead of the cursor. Frame Selected uses
`entityOrigin(selectedEntity)` and sets `m_X/m_Y` so that point lands at the
viewport center at the current zoom.

### 5. Panel toggles
Build Output flips the existing bool. Bottom panel needs a setter (or the
existing layout reference) from `BottomPanel.cpp`'s `g_Layout`.

### 6. Menu hints
Pass `keyHint(...)` to the matching `MenuItem`s (New/Open/Save As/Open
Scene/Preferences/Build Output). Add "Reset View", "Frame Selected" to the
View menu so the bindings are discoverable.

## Out of scope

- **Undo/Redo** (`Ctrl+Z`/`Ctrl+Y`): there is no undo system; separate task.
- **Copy/Paste entities**: Duplicate covers the common case.
- **Arrow-key nudge**: wants key repeat, which `MatchesKeyBinding` rejects on
  purpose; add later with its own repeat-allowed path if asked.
- **Panel-local shortcuts** (Ctrl+S inside Animation Graph / Clip Set /
  Prefab editor): would need focus-scoped dispatch; global Ctrl+S stays the
  scene save.

## Manual test

Rebind each new action in Preferences, restart, confirm it persisted.
Type in an entity name field and press `Delete`/`F`/`Escape`/`Home`: nothing
happens to the entity or camera. Open a modal, press `Escape`: only the modal
closes. Delete/Duplicate via key and via Inspector button behave the same.
