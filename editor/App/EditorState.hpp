#pragma once

#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_dialog.h>

#include <ASGE/Audio/AudioDevice.hpp>
#include <ASGE/Core/ECS/Entity.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Game/Assets/AssetManager.hpp>
#include <ASGE/Game/Scene/SceneManager.hpp>
#include <ASGE/Video/VideoSystem.hpp>

#include "App/EditorPrefs.hpp"
#include "App/UICreateDraft.hpp"
#include "Cpp/CppBuild.hpp"
#include "Cpp/Toolchain.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/Inspector.hpp"
#include "Platform/FileDialog.hpp"
#include "Project/ProjectManager.hpp"
#include "Viewport/ViewportOverlay.hpp"

inline constexpr SDL_DialogFileFilter kProjectFileFilters[]{ { "Project (*.asgeproject)", "asgeproject" } };
inline constexpr SDL_DialogFileFilter kSceneFileFilters[]{ { "Scene (*.asgescene)", "asgescene" } };
inline constexpr SDL_DialogFileFilter kPrefabFileFilters[]{ { "Prefab (*.asgeprefab)", "asgeprefab" } };

inline constexpr float kZoomStep = 1.1f; // per wheel notch or Zoom In/Out press

/** @brief A C++ project action requested by the menu or a shortcut, run once the menu state is known. */
enum class CppAction { None, Compile, Run, CompileAndRun };

/** @brief Everything the editor keeps alive across frames; the panels and handlers all take it by reference. */
struct EditorState
{
    // Persistence and engine
    std::filesystem::path m_SessionFilePath; // asge.session
    std::filesystem::path m_PrefsFilePath;   // asge.prefs
    EditorPrefs m_Prefs;
    EditorPrefs m_DraftPrefs;                // Preferences modal's draft, until Apply
    int m_RebindAction = -1;                 // action waiting for its new key, or -1
    asge::video::VideoSystem m_VideoSys;
    asge::filesystem::VirtualFileSystem m_Vfs;
    asge::game::asset::AssetManager m_Assets{ m_Vfs };
    asge::game::scene::SceneManager m_SceneManager{ m_Vfs };
    asge::audio::AudioDevice m_AudioDevice;  // only the Asset Inspector's audio preview uses it
    SDL_Window* m_Window = nullptr;
    SDL_Renderer* m_Renderer = nullptr;
    bool m_Running = true;
    float m_SessionAutosaveTimer = 0.0f;

    // Project and selection
    std::optional<Project> m_CurrentProject; // nullopt until a project is created or opened
    asge::ecs::Entity m_SelectedEntity = asge::ecs::Entity::Null();
    AssetPick m_SelectedAsset;               // last Assets panel entry clicked
    float m_GridSpacing = 50.0f;             // world units between grid lines
    int m_TargetGameWidth = 1280;            // game window preview size
    int m_TargetGameHeight = 720;
    int m_TargetGameFps = 60;

    // Viewport interaction
    WaypointEditState m_WaypointEdit;
    ColliderDrawState m_ColliderDraw;
    asge::ecs::Entity m_DraggingEntity = asge::ecs::Entity::Null();
    GizmoAxis m_DragAxis = GizmoAxis::None;  // None for a free drag
    bool m_PanningCamera = false;
    int m_DraggingWaypointIndex = -1;
    bool m_ColliderDragging = false;
    asge::math::Float2 m_ColliderDragStartWorld{};
    float m_HudGroupWidth = 0.0f;            // last frame's HUD group width, for centering

    // Modal drafts
    float m_DraftGridSpacing = 50.0f;
    int m_DraftTargetWidth = 1280;
    int m_DraftTargetHeight = 720;
    int m_DraftTargetFps = 60;
    char m_CreateProjectNameBuf[128] = "";
    std::filesystem::path m_CreateProjectFolder;
    float m_CreateProjectGrid = 50.0f;
    int m_CreateProjectWidth = 1280;
    int m_CreateProjectHeight = 720;
    int m_CreateProjectFps = 60;
    char m_CreateSceneNameBuf[128] = "";
    SceneKind m_CreateSceneKind = SceneKind::Screen;
    std::string m_CreateScenePlaceholder;
    char m_SceneNameBuf[128] = "";           // Rename Scene's field
    UICreateDraft m_UICreate;

    // Dialogs and panels
    FileDialogResult m_CreateProjectFolderDialogResult;
    FileDialogResult m_CppAsgeFolderDialogResult;
    FileDialogResult m_SaveProjectAsDialogResult;
    FileDialogResult m_OpenProjectDialogResult;
    FileDialogResult m_OpenSceneDialogResult;
    FileDialogResult m_SavePrefabDialogResult;
    asge::ecs::Entity m_PendingPrefabRoot = asge::ecs::Entity::Null(); // entity the open "Save as Prefab" dialog writes
    bool m_ShowAnimGraph = false;
    bool m_ShowClipSet = false;
    bool m_ShowQuestEditor = false;
    bool m_ShowNavGrid = false;
    bool m_AnimPreview = false;
    bool m_ShowBuildOutput = false;          // opens by itself when a compile or run starts

    // C++ project and toolchain
    CppBuild m_CppBuild;
    CppAction m_PendingCppAction = CppAction::None;
    char m_CppAsgeFolderBuf[512] = ASGE_EDITOR_SOURCE_DIR; // dev default: the tree this editor was built from
    std::future<std::vector<Toolchain>> m_ToolchainScan;
    std::vector<Toolchain> m_Toolchains;
    std::optional<std::string> m_PendingToolchainId; // set while the Switch Toolchain modal asks to confirm
    bool m_OpenToolchainModal = false;
    std::string m_ToolchainSwitchError;
    std::string m_DeleteCppError;

    // Per-frame: recomputed or cleared at the start of every frame
    std::optional<EditorAction> m_KeyAction; // a shortcut whose menu or panel code runs later this frame
    bool m_HasProject = false;
    bool m_HasActiveScene = false;
    bool m_CppLinked = false;
    bool m_FreshHasProject = false;          // recomputed after the modals that can replace the project
    bool m_FreshHasActiveScene = false;
    bool m_OpenCreateProjectModal = false;
    bool m_OpenCreateSceneModal = false;
    bool m_OpenCreateProjectFolderDialog = false;
    bool m_OpenSaveProjectAsDialog = false;
    bool m_OpenOpenProjectDialog = false;
    bool m_OpenOpenSceneDialog = false;
    bool m_OpenGridModal = false;
    bool m_OpenRenameSceneModal = false;
    bool m_OpenDeleteSceneModal = false;
    bool m_OpenGameWindowModal = false;
    bool m_OpenPrefsModal = false;
    bool m_OpenLayersModal = false;
    bool m_OpenCppProjectModal = false;
    bool m_OpenDeleteCppModal = false;
    bool m_OpenCppAsgeFolderDialog = false;
    std::filesystem::path m_OpenRecentPath;  // set by File > Open Recent
};

/** @brief Reads the live window state into the prefs and writes asge.prefs. */
void SaveEditorPrefsNow( EditorState& s ) noexcept;

/** @brief Writes asge.session with the open project and its active scene. */
void SaveEditorSessionNow( EditorState& s ) noexcept;

/** @brief Saves the current project file; a no-op without a project. */
void SaveProjectNow( EditorState& s ) noexcept;

/** @brief Saves the active scene; a no-op without one. */
void SaveActiveSceneNow( EditorState& s ) noexcept;

/** @brief Remembers inId as the build toolchain and saves the prefs. */
void SetToolchain( EditorState& s, std::string const& inId );

/** @brief CMake configure arguments of the chosen toolchain; empty if none is usable. */
std::vector<std::string> ChosenConfigureArgs( EditorState const& s );

/** @brief Menu hint text for an action's current key binding. */
std::string KeyHint( EditorState const& s, EditorAction inAction );

/** @brief The action bound to this key press, or -1. */
int BoundAction( EditorState const& s, SDL_KeyboardEvent const& inKey );

/** @brief Whether a shortcut may fire now: not under a popup, and bare keys not while typing. */
bool ShortcutAllowed( KeyBinding const& inBinding ) noexcept;

/** @brief World-space origin of inEntity's Transform, or {0,0} without one. */
asge::math::Float2 EntityOrigin( EditorState& s, asge::ecs::Entity inEntity ) noexcept;

/** @brief Zooms the camera by inFactor, keeping the world point under inScreenPos fixed. */
void ZoomCameraAt( EditorState& s, float inFactor, asge::math::Float2 inScreenPos ) noexcept;

/** @brief Center of the viewport in screen space. */
asge::math::Float2 ViewportCenter( EditorState& s ) noexcept;

/** @brief Pans the camera so the selected entity sits at the viewport center. */
void FrameSelected( EditorState& s ) noexcept;

/** @brief Clears the per-frame request flags and recomputes the frame-start project state. */
void BeginFrameState( EditorState& s );
