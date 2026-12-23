#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

#include <array>
#include <filesystem>
#include <string>
#include <vector>

// Widths of the two docked side panels, owned by EditorState; the draw functions
// write back whatever the user dragged them to.
struct DockLayout
{
    float m_LeftWidth  = 300.0f; // Entities panel width
    float m_RightWidth = 320.0f; // Inspector panel width
};

// The bottom panel's user-adjustable layout (see BottomPanel.hpp).
struct BottomPanelLayout
{
    float m_Height      = 240.0f; // panel height while not minimized
    bool  m_Minimized   = false;  // collapsed to its header row
    float m_MountsWidth = 280.0f; // VFS column
    float m_AssetsWidth = 380.0f; // asset browser column; the Log gets the rest
};

enum class EditorTheme { Dark, Light, Classic };

// Every action with a rebindable keyboard shortcut.
enum class EditorAction
{
    SaveScene, SaveProject, Compile, Run, CompileAndRun,
    NewScene, NewProject, OpenProject, OpenScene, SaveProjectAs, Preferences,
    CreateEntity, NewChild, CreateUIElement, CreatePath, CreateGroup,
    DeleteEntity, DuplicateEntity, DetachEntity, SaveAsPrefab, CollapseAll, Deselect,
    ResetView, ZoomIn, ZoomOut, FrameSelected, ToggleBuildOutput, ToggleBottomPanel,
    NewQuestSet, OpenQuestSet, OpenQuestEditor,
    Count
};

constexpr std::size_t kEditorActionCount = static_cast<std::size_t>( EditorAction::Count );

// One shortcut: a key plus an exact Ctrl/Shift/Alt mask.
struct KeyBinding
{
    SDL_Keycode m_Key  = SDLK_UNKNOWN; // SDLK_UNKNOWN = unbound
    SDL_Keymod  m_Mods = SDL_KMOD_NONE; // only SDL_KMOD_CTRL/SHIFT/ALT bits
};

// Everything saved to asge.prefs: project-agnostic editor state and preferences.
struct EditorPrefs
{
    int  m_WindowWidth     = 1280;  // main window size while not maximized
    int  m_WindowHeight    = 720;
    int  m_WindowX         = -1;    // -1 = let SDL center it
    int  m_WindowY         = -1;
    bool m_WindowMaximized = false;

    DockLayout        m_Dock;   // docked Entities/Inspector widths
    BottomPanelLayout m_Bottom; // bottom panel height and columns

    float       m_UiScale         = 1.0f;              // ImGui font + style scale
    EditorTheme m_Theme           = EditorTheme::Dark; // ImGui built-in color theme
    int         m_AutosaveSeconds = 30;                // session/prefs autosave interval
    std::string m_Toolchain;                           // build toolchain id, empty = CMake default

    std::array<KeyBinding, kEditorActionCount> m_Keys = {
        KeyBinding{ SDLK_S, SDL_KMOD_CTRL },  // SaveScene
        KeyBinding{ SDLK_P, SDL_KMOD_CTRL },  // SaveProject
        KeyBinding{ SDLK_F7, SDL_KMOD_NONE }, // Compile
        KeyBinding{ SDLK_F5, SDL_KMOD_CTRL }, // Run
        KeyBinding{ SDLK_F5, SDL_KMOD_NONE }, // CompileAndRun
        KeyBinding{ SDLK_N, SDL_KMOD_CTRL },                   // NewScene
        KeyBinding{ SDLK_N, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // NewProject
        KeyBinding{ SDLK_O, SDL_KMOD_CTRL },                   // OpenProject
        KeyBinding{ SDLK_O, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // OpenScene
        KeyBinding{ SDLK_S, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // SaveProjectAs
        KeyBinding{ SDLK_COMMA, SDL_KMOD_CTRL },               // Preferences
        KeyBinding{ SDLK_E, SDL_KMOD_CTRL },                   // CreateEntity
        KeyBinding{ SDLK_E, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // NewChild
        KeyBinding{ SDLK_U, SDL_KMOD_CTRL },                   // CreateUIElement
        KeyBinding{ SDLK_L, SDL_KMOD_CTRL },                   // CreatePath
        KeyBinding{ SDLK_G, SDL_KMOD_CTRL },                   // CreateGroup
        KeyBinding{ SDLK_DELETE, SDL_KMOD_NONE },              // DeleteEntity
        KeyBinding{ SDLK_D, SDL_KMOD_CTRL },                   // DuplicateEntity
        KeyBinding{},                                          // DetachEntity
        KeyBinding{},                                          // SaveAsPrefab
        KeyBinding{},                                          // CollapseAll
        KeyBinding{ SDLK_ESCAPE, SDL_KMOD_NONE },              // Deselect
        KeyBinding{ SDLK_HOME, SDL_KMOD_NONE },                // ResetView
        KeyBinding{ SDLK_EQUALS, SDL_KMOD_CTRL },              // ZoomIn
        KeyBinding{ SDLK_MINUS, SDL_KMOD_CTRL },               // ZoomOut
        KeyBinding{ SDLK_F, SDL_KMOD_NONE },                   // FrameSelected
        KeyBinding{ SDLK_B, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // ToggleBuildOutput
        KeyBinding{ SDLK_J, SDL_KMOD_CTRL },                   // ToggleBottomPanel
        KeyBinding{ SDLK_Q, SDL_KMOD_CTRL | SDL_KMOD_SHIFT },  // NewQuestSet
        KeyBinding{ SDLK_Q, SDL_KMOD_CTRL | SDL_KMOD_ALT },    // OpenQuestSet
        KeyBinding{ SDLK_Q, SDL_KMOD_CTRL },                   // OpenQuestEditor
    };

    std::vector<std::filesystem::path> m_RecentProjects; // most recent first
};

/**
 * @brief Reads asge.prefs from inPath into ioPrefs.
 *
 * Missing keys keep whatever ioPrefs already holds, unknown keys are ignored,
 * and every value is clamped to a sane range. A missing file is not an error;
 * an unparsable one logs a warning and leaves ioPrefs untouched, so a bad
 * prefs file never stops the editor from starting.
 */
void LoadEditorPrefs( std::filesystem::path const& inPath, EditorPrefs& ioPrefs ) noexcept;

/**
 * @brief Writes inPrefs to inPath as asge.prefs TOML, logging any failure.
 */
void SaveEditorPrefs( EditorPrefs const& inPrefs, std::filesystem::path const& inPath ) noexcept;

/**
 * @brief Replaces ImGui's style with inPrefs' theme scaled by its UI scale.
 *
 * Rebuilds from a default ImGuiStyle every call, so applying twice never
 * compounds the scale.
 */
void ApplyEditorStyle( EditorPrefs const& inPrefs ) noexcept;

/**
 * @brief Moves inPath to the front of ioPrefs' recent projects.
 *
 * Removes any earlier entry for the same path and keeps at most 10.
 */
void PushRecentProject( EditorPrefs& ioPrefs, std::filesystem::path const& inPath ) noexcept;

/**
 * @brief The action's display name, also its key in asge.prefs' [Keybindings].
 */
char const* EditorActionName( EditorAction inAction ) noexcept;

/**
 * @brief A binding as text, e.g. "Ctrl+Shift+S"; empty when unbound.
 */
std::string FormatKeyBinding( KeyBinding const& inBinding ) noexcept;

/**
 * @brief Parses FormatKeyBinding's text back, case-insensitively.
 *
 * Returns false (outBinding untouched) on an unknown key or modifier name.
 * An empty string parses as unbound.
 */
bool ParseKeyBinding( std::string const& inText, KeyBinding& outBinding ) noexcept;

/**
 * @brief Ctrl/Shift/Alt bits of an SDL modifier state, left/right merged.
 */
SDL_Keymod NormalizeKeyMods( SDL_Keymod inMods ) noexcept;

/**
 * @brief True when inEvent is a non-repeat key press of exactly inBinding.
 */
bool MatchesKeyBinding( KeyBinding const& inBinding, SDL_KeyboardEvent const& inEvent ) noexcept;
