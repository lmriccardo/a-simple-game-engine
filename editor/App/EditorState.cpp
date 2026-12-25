#include "App/EditorState.hpp"

#include <algorithm>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <imgui.h>

#include "Panels/BottomPanel.hpp"
#include "Project/EntityGroups.hpp"
#include "Project/SceneOps.hpp"

namespace fs = std::filesystem;
using asge::game::components::Transform;

void SaveEditorPrefsNow( EditorState& s ) noexcept
{
    SDL_WindowFlags const flags = SDL_GetWindowFlags( s.m_Window );
    s.m_Prefs.m_WindowMaximized = ( flags & SDL_WINDOW_MAXIMIZED ) != 0;
    if ( !( flags & ( SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN ) ) )
    {
        SDL_GetWindowSize( s.m_Window, &s.m_Prefs.m_WindowWidth, &s.m_Prefs.m_WindowHeight );
        SDL_GetWindowPosition( s.m_Window, &s.m_Prefs.m_WindowX, &s.m_Prefs.m_WindowY );
    }
    s.m_Prefs.m_Bottom = GetBottomPanelLayout();
    SaveEditorPrefs( s.m_Prefs, s.m_PrefsFilePath );
}

void SaveEditorSessionNow( EditorState& s ) noexcept
{
    std::optional<fs::path> const activeScenePath =
        ( s.m_CurrentProject && s.m_CurrentProject->m_ActiveSceneIndex >= 0
          && s.m_CurrentProject->m_ActiveSceneIndex < static_cast<int>( s.m_CurrentProject->m_Scenes.size() ) )
        ? std::optional<fs::path>( s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex].m_Path )
        : std::nullopt;
    std::optional<fs::path> const projectPath =
        s.m_CurrentProject ? std::optional<fs::path>( s.m_CurrentProject->m_FilePath ) : std::nullopt;
    if ( auto const r = SaveEditorSession( projectPath, activeScenePath, s.m_SessionFilePath ); !r ) r.LogError();
}

void SaveProjectNow( EditorState& s ) noexcept
{
    if (!s.m_CurrentProject) return;
    auto const saveResult = SaveProject(
        s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
    if (!saveResult) saveResult.LogError();
    else LOG_INFO("Project saved to ", s.m_CurrentProject->m_FilePath.string());
}

void SaveActiveSceneNow( EditorState& s ) noexcept
{
    if (!s.m_CurrentProject
     || s.m_CurrentProject->m_ActiveSceneIndex < 0
     || s.m_CurrentProject->m_ActiveSceneIndex >= static_cast<int>(s.m_CurrentProject->m_Scenes.size())) return;
    auto& active = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
    auto const saveResult = SaveSceneWithGroups( s.m_SceneManager, active.m_Path );
    if (!saveResult) saveResult.LogError();
    else
    {
        active.m_Dirty = false;
        LOG_INFO("Scene saved to ", active.m_Path.string());
    }
}

void SetToolchain( EditorState& s, std::string const& inId )
{
    s.m_Prefs.m_Toolchain = inId;
    SaveEditorPrefsNow(s);
}

std::vector<std::string> ChosenConfigureArgs( EditorState const& s )
{
    for ( auto const& toolchain : s.m_Toolchains )
    {
        if ( toolchain.m_Usable && toolchain.m_Id == s.m_Prefs.m_Toolchain ) return toolchain.m_ConfigureArgs;
    }
    return {};
}

std::string KeyHint( EditorState const& s, EditorAction inAction )
{
    return FormatKeyBinding( s.m_Prefs.m_Keys[static_cast<std::size_t>( inAction )] );
}

int BoundAction( EditorState const& s, SDL_KeyboardEvent const& inKey )
{
    for ( std::size_t i = 0; i < kEditorActionCount; ++i )
    {
        if ( MatchesKeyBinding( s.m_Prefs.m_Keys[i], inKey ) ) return static_cast<int>( i );
    }
    return -1;
}

bool ShortcutAllowed( KeyBinding const& inBinding ) noexcept
{
    if ( ImGui::IsPopupOpen( "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel ) ) return false;
    bool const bare = !( inBinding.m_Mods & ( SDL_KMOD_CTRL | SDL_KMOD_ALT ) );
    return !bare || !ImGui::GetIO().WantTextInput;
}

asge::math::Float2 EntityOrigin( EditorState& s, asge::ecs::Entity inEntity ) noexcept
{
    if ( auto t = s.m_SceneManager.GetRegistry().GetComponent<Transform>( inEntity ) )
    {
        return { t.Value().get().m_WorldCoordinates.x(), t.Value().get().m_WorldCoordinates.y() };
    }
    return {};
}

void ZoomCameraAt( EditorState& s, float inFactor, asge::math::Float2 inScreenPos ) noexcept
{
    auto& videoRenderer = s.m_VideoSys.GetRenderer();
    auto camera = videoRenderer.GetCamera();
    auto const& viewport = videoRenderer.GetViewport();
    auto const worldBefore = asge::video::ScreenToWorld( camera, viewport, inScreenPos );
    camera.m_Zoom = std::clamp( camera.m_Zoom * inFactor, 0.1f, 10.0f );
    camera.m_X = worldBefore.x() - ( inScreenPos.x() - viewport.m_X ) / camera.m_Zoom;
    camera.m_Y = worldBefore.y() - ( inScreenPos.y() - viewport.m_Y ) / camera.m_Zoom;
    videoRenderer.SetCamera( camera );
}

asge::math::Float2 ViewportCenter( EditorState& s ) noexcept
{
    auto const& viewport = s.m_VideoSys.GetRenderer().GetViewport();
    return { viewport.m_X + viewport.m_Width * 0.5f, viewport.m_Y + viewport.m_Height * 0.5f };
}

void FrameSelected( EditorState& s ) noexcept
{
    if ( s.m_SelectedEntity == asge::ecs::Entity::Null() ) return;
    auto& videoRenderer = s.m_VideoSys.GetRenderer();
    auto camera = videoRenderer.GetCamera();
    auto const& viewport = videoRenderer.GetViewport();
    auto const origin = EntityOrigin(s, s.m_SelectedEntity );
    camera.m_X = origin.x() - viewport.m_Width * 0.5f / camera.m_Zoom;
    camera.m_Y = origin.y() - viewport.m_Height * 0.5f / camera.m_Zoom;
    videoRenderer.SetCamera( camera );
}

void BeginFrameState( EditorState& s )
{
    s.m_HasProject = s.m_CurrentProject.has_value();
    s.m_HasActiveScene = s.m_HasProject
        && s.m_CurrentProject->m_ActiveSceneIndex >= 0
        && s.m_CurrentProject->m_ActiveSceneIndex < static_cast<int>(s.m_CurrentProject->m_Scenes.size());

    s.m_OpenCreateProjectModal = false;
    s.m_OpenCreateSceneModal = false;
    s.m_OpenCreateProjectFolderDialog = false;
    s.m_OpenSaveProjectAsDialog = false;
    s.m_OpenOpenProjectDialog = false;
    s.m_OpenOpenSceneDialog = false;
    s.m_OpenGridModal = false;
    s.m_OpenRenameSceneModal = false;
    s.m_OpenDeleteSceneModal = false;
    if ( s.m_ToolchainScan.valid() && s.m_ToolchainScan.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready )
    {
        s.m_Toolchains = s.m_ToolchainScan.get();
    }
    s.m_OpenGameWindowModal = false;
    s.m_OpenPrefsModal = false;
    s.m_OpenLayersModal = false;
    s.m_OpenRecentPath.clear(); // set by File > Open Recent, opened through openProjectDialogResult below
    s.m_OpenCppProjectModal = false;
    s.m_OpenDeleteCppModal = false;
    s.m_OpenCppAsgeFolderDialog = false;
    s.m_CppLinked = s.m_HasProject && IsCppProjectLinked(s.m_CurrentProject->m_FilePath);
    switch (s.m_KeyAction.value_or(EditorAction::Count))
    {
        case EditorAction::NewScene:      s.m_OpenCreateSceneModal = s.m_HasProject; break;
        case EditorAction::NewProject:    s.m_OpenCreateProjectModal = true; break;
        case EditorAction::OpenProject:   s.m_OpenOpenProjectDialog = true; break;
        case EditorAction::OpenScene:     s.m_OpenOpenSceneDialog = s.m_HasProject; break;
        case EditorAction::SaveProjectAs: s.m_OpenSaveProjectAsDialog = s.m_HasProject; break;
        case EditorAction::Preferences:   s.m_OpenPrefsModal = true; break;
        default: break;
    }
}
