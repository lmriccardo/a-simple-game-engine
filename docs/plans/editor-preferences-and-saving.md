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
```

User-facing preferences are only what is cheap and clearly useful now: UI
scale (high-DPI screens), the ImGui built-in theme, the autosave interval, and
moving the toolchain choice in so `toolchain.txt` can go. Add more when
someone asks for one.

## Steps

### 1. `EditorPrefs` I/O
- [ ] `editor/EditorPrefs.hpp/.cpp`: the struct with defaults as in the TOML
      above, plus `LoadEditorPrefs`/`SaveEditorPrefs`. Add both files to
      `editor/CMakeLists.txt`.
- [ ] Clamp on load: sizes ≥ the existing minimums (`kMinHeight`,
      `kMinColumnWidth`), `UiScale` in [0.5, 3], `AutosaveSeconds` ≥ 5,
      unknown `Theme` → `Dark`.

### 2. Startup and shutdown in `main.cpp`
- [ ] Compute `prefsFilePath = sessionFilePath.parent_path() / "asge.prefs"`
      next to `sessionFilePath`.
- [ ] Load prefs **before** `videoSys.Initialize` so the window opens at the
      saved size. Apply position/maximized right after with
      `SDL_SetWindowPosition` / `SDL_MaximizeWindow`. If the saved position is
      off every display (monitor unplugged), center the window instead
      (`SDL_GetDisplayForRect` returns 0).
- [ ] Every save (autosave tick + exit + Preferences apply): read the live
      window state (`SDL_GetWindowSize/Position`, `SDL_GetWindowFlags` &
      `SDL_WINDOW_MAXIMIZED`; skip size/pos while maximized so un-maximizing
      restores the old size) plus the layout values, then `SaveEditorPrefs`.
- [ ] `kSessionAutosaveInterval` → `prefs.m_AutosaveSeconds`.

### 3. Layout state comes out of the panels
- [ ] `BottomPanel`: replace the four `g_*` globals with a
      `BottomPanelLayout` struct passed by reference into `DrawBottomPanel`
      (main owns it inside `EditorPrefs`). `g_ForceHeight` stays internal.
- [ ] Docked panel widths: do [#12](editor-docked-entities-inspector.md)
      first. It replaces `kEditorPanelWidth` with a runtime `DockLayout`
      that already writes back user-dragged widths, so here it only needs to
      live inside `EditorPrefs` and be saved/loaded.

### 4. Toolchain migration
- [ ] Read `Toolchain` from prefs. If empty and `toolchain.txt` exists, use
      that file's line once (the next save writes it to prefs), then delete
      `toolchain.txt`.
- [ ] Every place that writes `toolchain.txt` now sets
      `prefs.m_Toolchain` and saves prefs.

### 5. Preferences window
- [ ] `Edit > Preferences...` (or `File` if there is no Edit menu) opens a
      modal: UI scale slider, Theme combo, Autosave seconds, a read-only
      Toolchain line pointing at the existing Switch Toolchain action, and a
      `Reset Layout` button (restores the layout defaults now).
      `Apply`/`Cancel` use draft copies, the same way as the existing
      Grid/Game Window Settings modals (`main.cpp:~1657`).
- [ ] Apply theme with `ImGui::StyleColorsDark/Light/Classic` and scale with
      `ImGuiStyle::ScaleAllSizes` + `io.FontGlobalScale` on a style rebuilt
      from defaults (scaling the current style again would compound).

### 6. Docs
- [ ] `docs/level_editor_roadmap/roadmap.md`: new `## Phase 21 — Preferences
      and Layout Persistence`, written as the goal, not as a list of fixes.
- [ ] Doxygen on every new declaration as `CLAUDE.md` requires; short `//`
      comments on struct fields.
- [ ] `graphify update .`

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

## Out of scope
- Re-enabling `imgui.ini` / saving every ImGui window's position.
- Per-project preferences (project data stays in `.asgeproject`).
- Keybinding customization, recent-projects list. Separate tasks if wanted.
