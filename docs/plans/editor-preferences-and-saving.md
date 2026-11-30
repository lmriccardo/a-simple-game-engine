# Plan — Editor: Preferences and Saving

Vikunja: ASGE › Editor #13 *"Editor: Preferences and Savings"*. Task text:
there are no preferences yet. Add some (pick on demand), and save them plus
editor meta-state (panel widths and so on) in a **project-agnostic** file.

## What the editor saves today

| Data | Where | Notes |
|---|---|---|
| Open project + active scene | `asge.session` (TOML, `[Session]`) in `SDL_GetPrefPath("ASGE","Editor")` | `SaveEditorSession`/`LoadEditorSession` in `editor/ProjectManager.{hpp,cpp}`; autosaved every 30 s (`kSessionAutosaveInterval`, `main.cpp:827`) and on exit |
| Build toolchain id | `toolchain.txt` next to `asge.session` | one raw line, read/written ad hoc in `main.cpp:~800` |
| Grid spacing, game window size/FPS | `.asgeproject` | per project, stays there |
| Panel layout | **nowhere** | `imgui.ini` is off on purpose (`IniFilename = nullptr`, `main.cpp:640`) because it overrode every `FirstUseEver` default |
| Editor window size | **nowhere** | always `1280x720` (`main.cpp:604`) |

Layout state that resets every launch:
- `editor/BottomPanel.cpp`: `g_Height` (240), `g_Minimized`, `g_MountsWidth` (280), `g_AssetsWidth` (380). File-local globals.
- Right column width: `kEditorPanelWidth` (300, `editor/Inspector.hpp:18`), a `constexpr`.
- Main window size, position, maximized.

## Design

- **New file `asge.prefs`** (TOML) next to `asge.session`. Kept separate:
  the session is *what is open*, prefs are *how the editor looks and behaves*.
  Deleting one must not reset the other.
- **One struct, two free functions**, the same shape as the session I/O:
  `EditorPrefs` + `LoadEditorPrefs(path, EditorPrefs&)` /
  `SaveEditorPrefs(EditorPrefs const&, path)` in new
  `editor/EditorPrefs.{hpp,cpp}`. TOML via the existing `TOMLBuilder` /
  `TOMLTableView`. No registry, no reflection, no generic settings system.
- **Missing or broken file → defaults.** Unknown keys are ignored, missing
  keys keep their default value (`Get<T>(key, default)`), parse errors are
  logged as warnings. A bad prefs file must never stop the editor from starting.
- **Saved by the existing session autosave timer and on exit**, plus right
  after the Preferences window applies a change. No separate timer, no
  dirty tracking.
- **`imgui.ini` stays off.** We save only the few values we own; ImGui's
  saving would bring the `FirstUseEver` problem back.

### Contents (v1)

```toml
[Window]          # main editor window
Width = 1280
Height = 720
X = -1            # -1 = let SDL center it
Y = -1
Maximized = false

[Layout]
BottomHeight = 240.0
BottomMinimized = false
MountsWidth = 280.0
AssetsWidth = 380.0
LeftPanelWidth = 300.0     # DockLayout from #12 (docked Entities)
RightPanelWidth = 320.0    # DockLayout from #12 (docked Inspector)

[Preferences]
UiScale = 1.0              # ImGui font + style scale
Theme = "Dark"             # Dark | Light | Classic (ImGui built-ins)
AutosaveSeconds = 30       # session/prefs autosave interval
Toolchain = ""             # replaces toolchain.txt

[Keybindings]              # "Mod+Mod+Key", key part is SDL_GetKeyName text
SaveScene = "Ctrl+S"
SaveProject = "Ctrl+P"
Compile = "F7"
Run = "Ctrl+F5"
CompileAndRun = "F5"

[Recent]
Projects = ["C:/.../Game.asgeproject", ...]   # most recent first, max 10
```

User-facing preferences are only what is cheap and clearly useful now: UI
scale (high-DPI screens), the ImGui built-in theme, the autosave interval, and
moving the toolchain choice in so `toolchain.txt` can go, rebindable
shortcuts and a recent-projects list. Add more when someone asks for one.

### Keybindings
- Only the actions that already have a shortcut are rebindable: Save Scene,
  Save Project, Compile, Run, Compile and Run. `Esc` (cancel a viewport
  mode) stays fixed.
- A binding is one `SDL_Keycode` plus a Ctrl/Shift/Alt mask, stored as text
  (`"Ctrl+Shift+S"`) so the file stays hand-editable. Key names go through
  `SDL_GetKeyName`/`SDL_GetKeyFromName`; an unparsable string keeps the
  default.
- Matching is exact on modifiers, so `F5` and `Ctrl+F5` stay distinct.
  Key repeats never fire an action.
- Menu items show the live binding as their shortcut hint.

### Recent projects
- A most-recent-first list of `.asgeproject` paths, capped at 10, stored in
  prefs (project-agnostic, so it belongs here and not in a project).
- A project is pushed to the front when it is created, opened, or resumed
  from `asge.session`.
- `File > Open Recent` lists them; picking one goes through the same code
  path as `File > Open...`. A path that no longer exists is shown disabled,
  and `Clear Recent` empties the list.

## Steps

### 1. `EditorPrefs` I/O
- [x] `editor/EditorPrefs.hpp/.cpp`: the struct with defaults as in the TOML
      above, plus `LoadEditorPrefs`/`SaveEditorPrefs`. Add both files to
      `editor/CMakeLists.txt`.
- [x] Clamp on load: sizes ≥ the existing minimums (`kMinHeight`,
      `kMinColumnWidth`), `UiScale` in [0.5, 3], `AutosaveSeconds` ≥ 5,
      unknown `Theme` → `Dark`.

### 2. Startup and shutdown in `main.cpp`
- [x] Compute `prefsFilePath = sessionFilePath.parent_path() / "asge.prefs"`
      next to `sessionFilePath`.
- [x] Load prefs **before** `videoSys.Initialize` so the window opens at the
      saved size. Apply position/maximized right after with
      `SDL_SetWindowPosition` / `SDL_MaximizeWindow`. If the saved position is
      off every display (monitor unplugged), center the window instead
      (`SDL_GetDisplayForRect` returns 0).
- [x] Every save (autosave tick + exit + Preferences apply): read the live
      window state (`SDL_GetWindowSize/Position`, `SDL_GetWindowFlags` &
      `SDL_WINDOW_MAXIMIZED`; skip size/pos while maximized so un-maximizing
      restores the old size) plus the layout values, then `SaveEditorPrefs`.
- [x] `kSessionAutosaveInterval` → `prefs.m_AutosaveSeconds`.

### 3. Layout state comes out of the panels
- [x] `BottomPanel`: group the four `g_*` globals into one
      `BottomPanelLayout` (declared in `EditorPrefs.hpp`), read/written by
      main through `GetBottomPanelLayout`/`SetBottomPanelLayout`. Not passed
      by reference: `BottomPanelHeight()` is also called from the docked
      panels in `Inspector.cpp`, which have no access to main's state.
      `SetBottomPanelLayout` forces the height once (`g_ForceHeight`).
- [x] Docked panel widths: do [#12](editor-docked-entities-inspector.md)
      first. It replaces `kEditorPanelWidth` with a runtime `DockLayout`
      that already writes back user-dragged widths, so here it only needs to
      live inside `EditorPrefs` and be saved/loaded.

### 4. Toolchain migration
- [x] Read `Toolchain` from prefs. If empty and `toolchain.txt` exists, use
      that file's line once (the next save writes it to prefs), then delete
      `toolchain.txt`.
- [x] Every place that writes `toolchain.txt` now sets
      `prefs.m_Toolchain` and saves prefs.

### 5. Preferences window
- [x] `Edit > Preferences...` (or `File` if there is no Edit menu) opens a
      modal: UI scale slider, Theme combo, Autosave seconds, a read-only
      Toolchain line pointing at the existing Switch Toolchain action, and a
      `Reset Layout` button (restores the layout defaults now).
      `Apply`/`Cancel` use draft copies, the same way as the existing
      Grid/Game Window Settings modals (`main.cpp:~1657`).
- [x] Apply theme with `ImGui::StyleColorsDark/Light/Classic` and scale with
      `ImGuiStyle::ScaleAllSizes` + `io.FontGlobalScale` on a style rebuilt
      from defaults (scaling the current style again would compound).

### 6. Keybindings
- [x] `EditorAction` enum + `KeyBinding` in `EditorPrefs.hpp`, with
      `FormatKeyBinding`/`ParseKeyBinding`/`MatchesKeyBinding`.
- [x] The Ctrl+S/Ctrl+P/F7/F5/Ctrl+F5 checks in the event loop become one
      loop over the bindings; menu hints use `FormatKeyBinding`.
- [x] Preferences window: a `Keybindings` section, one row per action with
      a `Rebind` button. While waiting, the next non-modifier key down is
      captured into the draft (`Esc` cancels) and is not dispatched as an
      action. Two actions sharing a binding are flagged in red.

### 7. Recent projects
- [x] `PushRecentProject(prefs, path)`: dedupe, move to front, cap at 10.
- [x] Call it after create, open and session resume.
- [x] `File > Open Recent` submenu feeding `openProjectDialogResult`, so
      the existing open path (save current, load, switch to scene 0) runs.

### 8. Docs
- [x] `docs/level_editor_roadmap/roadmap.md`: new `## Phase 22 — Preferences
      and Layout Persistence`, written as the goal, not as a list of fixes.
- [x] Doxygen on every new declaration as `CLAUDE.md` requires; short `//`
      comments on struct fields.
- [x] `graphify update .`

## Testing
Editor-only change: no engine ctest run needed. Manual check after
implementation (launch the editor, then hand over for the user's own test):
1. First launch with no `asge.prefs` → defaults, file created on exit.
2. Resize/move/maximize the window, drag the bottom panel height and both
   splitters, widen the right column, quit, relaunch → everything restored.
3. Change scale/theme/autosave in Preferences → applied immediately and
   still there after relaunch.
4. Existing `toolchain.txt` → same toolchain selected, file gone, value in
   `asge.prefs`.
5. Corrupt `asge.prefs` (junk text) → editor starts with defaults and logs a
   warning.
6. Saved position on a monitor that no longer exists → window centered.
7. Rebind Save Scene to `Ctrl+Shift+S` → old chord does nothing, new one
   saves, menu hint updated, binding still there after relaunch.
8. Open two projects → both in `File > Open Recent`, newest first; picking
   one opens it; rename one on disk → shown disabled.

## Out of scope
- Re-enabling `imgui.ini` / saving every ImGui window's position.
- Per-project preferences (project data stays in `.asgeproject`).
- Rebinding every ImGui/viewport interaction (mouse buttons, `Esc`, Delete).
- Recent scenes (a project already remembers its active scene).
