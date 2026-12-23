#include "App/EditorApp.hpp"

#include <chrono>
#include <fstream>
#include <future>

#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>

#include <ASGE/Core/Filesystem/FileIO.hpp>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Core/Time/Time.hpp>

#include "App/DialogResults.hpp"
#include "App/EditorPanels.hpp"
#include "App/Huds.hpp"
#include "App/MainMenuBar.hpp"
#include "App/Modals/Modals.hpp"
#include "App/Window.hpp"
#include "Panels/BottomPanel.hpp"
#include "Panels/ConsolePanel.hpp"
#include "Project/SceneOps.hpp"
#include "Viewport/ViewportInput.hpp"
#include "Viewport/ViewportRender.hpp"

namespace fs = std::filesystem;

bool InitEditor( EditorState& s )
{
    LOG_INSTANCE().SetLogLevel(asge::logger::LogLevel::Debug);

    s.m_SessionFilePath = [] {
        char* const pref = SDL_GetPrefPath( "ASGE", "Editor" );
        if ( !pref ) return fs::path( "asge.session" );
        fs::path path = fs::path( pref ) / "asge.session";
        SDL_free( pref );
        return path;
    }();
    // How the editor looks and behaves (window, panel layout, preferences,
    // keybindings, recent projects); separate from asge.session, which is what is open.
    s.m_PrefsFilePath = s.m_SessionFilePath.parent_path() / "asge.prefs";
    LoadEditorPrefs( s.m_PrefsFilePath, s.m_Prefs ); // before the window exists, so it opens at the saved size

    auto const initResult = s.m_VideoSys.Initialize(
        "ASGE Editor", s.m_Prefs.m_WindowWidth, s.m_Prefs.m_WindowHeight, asge::video::GraphicsBackend::SDL, /*inResizable=*/true);
    if (!initResult)
    {
        initResult.LogError();
        return false;
    }

    if ( auto const audioInit = s.m_AudioDevice.Initialize(); !audioInit ) audioInit.LogError();

    s.m_Window = static_cast<SDL_Window*>(s.m_VideoSys.GetWindow().NativeHandle());
    s.m_Renderer = static_cast<SDL_Renderer*>(s.m_VideoSys.GetRenderer().NativeHandle());
    SetWindowIcon(s.m_Window);
    if ( s.m_Prefs.m_WindowX != -1 || s.m_Prefs.m_WindowY != -1 )
    {
        // Only restore a position whose title bar lands on a connected display (a monitor may have been unplugged).
        SDL_Point const grip{ s.m_Prefs.m_WindowX + 40, s.m_Prefs.m_WindowY + 10 };
        bool onScreen = false;
        int displayCount = 0;
        if ( SDL_DisplayID* const displays = SDL_GetDisplays( &displayCount ) )
        {
            for ( int i = 0; i < displayCount; ++i )
            {
                SDL_Rect bounds;
                if ( SDL_GetDisplayBounds( displays[i], &bounds ) && SDL_PointInRect( &grip, &bounds ) ) onScreen = true;
            }
            SDL_free( displays );
        }
        if ( onScreen ) SDL_SetWindowPosition( s.m_Window, s.m_Prefs.m_WindowX, s.m_Prefs.m_WindowY );
    }
    if ( s.m_Prefs.m_WindowMaximized ) SDL_MaximizeWindow( s.m_Window );

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    // No imgui.ini -- ImGui otherwise persists every window's position/
    // size/collapsed-state there and reloads it next launch, which silently
    // overrides every ImGuiCond_FirstUseEver hint below after the first run
    // (ImGui treats a window with saved settings as "already placed").
    // Every panel should open at its coded default position every time.
    ImGui::GetIO().IniFilename = nullptr;
    // Draw the cursor ourselves rather than relying on SDL/X11's system
    // cursor -- under WSLg, the nested compositor's cursor-theme lookup can
    // silently fail, leaving the real OS cursor invisible (but still
    // functional) with no fix on the engine/editor side. This bypasses that
    // entirely instead of chasing an environment-specific rendering bug.
    ImGui::GetIO().MouseDrawCursor = true;
    ImGui_ImplSDL3_InitForSDLRenderer(s.m_Window, s.m_Renderer);
    ImGui_ImplSDLRenderer3_Init(s.m_Renderer);
    ApplyEditorStyle( s.m_Prefs );
    SetBottomPanelLayout( s.m_Prefs.m_Bottom );

    InitConsolePanel(); // connects to Logger's OnLog signal -- there's no terminal to read LOG_* output from otherwise

    if ( fs::path const legacyToolchainPath = s.m_SessionFilePath.parent_path() / "toolchain.txt";
         fs::exists( legacyToolchainPath ) )
    {
        if ( s.m_Prefs.m_Toolchain.empty() )
        {
            std::ifstream in( legacyToolchainPath );
            std::getline( in, s.m_Prefs.m_Toolchain );
        }
        SaveEditorPrefs( s.m_Prefs, s.m_PrefsFilePath );
        std::error_code removeError;
        fs::remove( legacyToolchainPath, removeError );
    }
    s.m_ToolchainScan = std::async( std::launch::async, ScanToolchains );

    if ( fs::exists( s.m_SessionFilePath ) )
    {
        std::optional<fs::path> sessionProjectPath;
        std::optional<fs::path> sessionActiveScenePath;
        auto const sessionLoadResult = LoadEditorSession( s.m_SessionFilePath, sessionProjectPath, sessionActiveScenePath );
        if ( !sessionLoadResult ) sessionLoadResult.LogError();
        else if ( sessionProjectPath && fs::exists( *sessionProjectPath ) )
        {
            Project loaded;
            auto const projectResult = LoadProject(
                s.m_Vfs, *sessionProjectPath, loaded, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps );
            if ( !projectResult )
            {
                projectResult.LogError();
            }
            else
            {
                s.m_CurrentProject = std::move( loaded );
                PushRecentProject( s.m_Prefs, s.m_CurrentProject->m_FilePath );
                UpdateWindowTitle( s.m_Window, &*s.m_CurrentProject );

                int resumeIndex = -1;
                if ( sessionActiveScenePath )
                {
                    for ( std::size_t i = 0; i < s.m_CurrentProject->m_Scenes.size(); ++i )
                    {
                        if ( s.m_CurrentProject->m_Scenes[i].m_Path == *sessionActiveScenePath )
                        {
                            resumeIndex = static_cast<int>( i );
                            break;
                        }
                    }
                }
                if ( resumeIndex < 0 ) resumeIndex = FirstPrimaryScene( *s.m_CurrentProject );
                if ( resumeIndex >= 0 )
                {
                    SwitchToScene(
                        *s.m_CurrentProject, resumeIndex, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SelectedEntity );
                }
                LOG_INFO( "Resumed project from ", sessionProjectPath->string() );
            }
        }
    }
    return true;
}

void RunFrame( EditorState& s )
{
    HealEditModes(s);

    ProcessEvents(s);

    // Keeps the viewport exactly matching the live window size every
    // frame, origin pinned at (0,0) -- see the resizable-window comment
    // above for why this replaced an SDL_EVENT_WINDOW_RESIZED handler.
    // The docked panels are overlays on top of it, so resizing them never
    // moves the scene. Cheap to call unconditionally: SetViewport is just
    // a struct assignment plus one SDL_SetRenderViewport call.
    {
        auto const winSize = s.m_VideoSys.GetWindow().Size();
        s.m_VideoSys.GetRenderer().SetViewport( asge::video::Viewport{
            0.0f, 0.0f, static_cast<float>( winSize.x() ), static_cast<float>( winSize.y() ) } );
    }

    GET_TIMESYSTEM.Tick();

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    HandleDialogResults(s);

    BeginFrameState(s);

    DrawMainMenuBar(s);

    RunMenuRequests(s);

    OpenRequestedPopups(s);

    DrawGridModal(s);

    DrawGameWindowModal(s);

    DrawCreateProjectModal(s);

    DrawDeleteCppModal(s);

    DrawSwitchToolchainModal(s);

    DrawPreferencesModal(s);

    DrawNewCppProjectModal(s);

    DrawCreateSceneModal(s);

    OpenRequestedDialogs(s);

    DrawSceneModals(s);

    DrawHuds(s);

    auto const entityListResult = DrawEntityPanel(s);

    DrawUIElementModals(s, entityListResult);

    ApplyHierarchyAction(s, entityListResult);

    DrawInspectorSection(s);

    DrawAssetsSection(s);

    DrawDesignerPanels(s);

    RenderViewport(s);

    s.m_SessionAutosaveTimer += asge::time::DeltaTime();
    if (s.m_SessionAutosaveTimer >= static_cast<float>(s.m_Prefs.m_AutosaveSeconds))
    {
        s.m_SessionAutosaveTimer = 0.0f;
        SaveEditorSessionNow(s);
        SaveEditorPrefsNow(s);
    }
}

void ShutdownEditor( EditorState& s )
{
    SaveEditorSessionNow(s); // one last save on a clean exit, not just periodic
    SaveEditorPrefsNow(s);

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}
