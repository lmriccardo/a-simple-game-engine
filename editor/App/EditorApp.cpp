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
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Resources/ScreenSpaceCamera.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>
#include <ASGE/Game/Systems/AnimatorSystem.hpp>
#include <ASGE/Game/Systems/RenderSystem.hpp>
#include <ASGE/Game/Systems/TransformPropagationSystem.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>

#include "App/Window.hpp"
#include "Cpp/BuildOutput.hpp"
#include "Cpp/CppBuild.hpp"
#include "Cpp/CppProject.hpp"
#include "Cpp/Toolchain.hpp"
#include "Designers/AnimGraph/AnimGraphPanel.hpp"
#include "Designers/Quest/QuestEditorPanel.hpp"
#include "Panels/AnimClipSetPanel.hpp"
#include "Panels/AnimPreview.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/AssetInspector.hpp"
#include "Panels/BottomPanel.hpp"
#include "Panels/BuildOutputPanel.hpp"
#include "Panels/ConsolePanel.hpp"
#include "Panels/Inspector.hpp"
#include "Panels/VfsPanel.hpp"
#include "Platform/FileDialog.hpp"
#include "Project/EntityGroups.hpp"
#include "Project/EntityOps.hpp"
#include "Project/PrefabEditor.hpp"
#include "Project/ProjectManager.hpp"
#include "Project/SceneOps.hpp"
#include "Viewport/Picking.hpp"
#include "Viewport/ViewportOverlay.hpp"

namespace fs = std::filesystem;

namespace
{
using asge::game::components::Transform;
using asge::game::components::Path;
using asge::game::components::PathFollow;
using asge::game::components::Collider;
using asge::game::components::Sprite;
using asge::game::components::AudioSource;
using asge::game::components::RenderInfo;
using asge::game::components::AttachChild;
using asge::game::components::DetachChild;
using asge::ecs::components::DestroyEntityGraph;
}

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
    // Self-heals WaypointEditState rather than resetting it at every
    // place its target entity could become invalid (Delete, a scene
    // switch/evict) -- one guard here covers all of them.
    if (s.m_WaypointEdit.m_Active
     && !s.m_SceneManager.GetRegistry().HasComponent<Path>(s.m_WaypointEdit.m_Entity))
    {
        s.m_WaypointEdit.Reset();
        s.m_DraggingWaypointIndex = -1;
    }
    if (s.m_ColliderDraw.m_Active
     && !s.m_SceneManager.GetRegistry().HasComponent<Collider>(s.m_ColliderDraw.m_Entity))
    {
        s.m_ColliderDraw = ColliderDrawState{};
        s.m_ColliderDragging = false;
    }

    // A shortcut whose menu or panel code runs later this frame; applied there.
    s.m_KeyAction.reset();

    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT)
        {
            s.m_Running = false;
        }
        else if (event.type == SDL_EVENT_KEY_DOWN && s.m_RebindAction >= 0)
        {
            // Preferences > Rebind: the next non-modifier key becomes the binding, Esc cancels.
            SDL_Keycode const key = event.key.key;
            bool const isModifier = key == SDLK_LCTRL || key == SDLK_RCTRL || key == SDLK_LSHIFT || key == SDLK_RSHIFT
                || key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI;
            // Esc is left to the Preferences modal, so it cancels the rebind without also closing it
            if (key != SDLK_ESCAPE && !isModifier)
            {
                s.m_DraftPrefs.m_Keys[static_cast<std::size_t>(s.m_RebindAction)] = KeyBinding{ key, NormalizeKeyMods(event.key.mod) };
                s.m_RebindAction = -1;
            }
        }
        else if (event.type == SDL_EVENT_KEY_DOWN
               && event.key.key == SDLK_ESCAPE
               && s.m_WaypointEdit.m_Active)
        {
            // Cancel -- restore whatever the entity's waypoints were
            // before this mode started.
            if (auto pf = s.m_SceneManager.GetRegistry().GetComponent<Path>(s.m_WaypointEdit.m_Entity))
            {
                pf.Value().get().m_Waypoints = s.m_WaypointEdit.m_Snapshot;
                RebuildPath(pf.Value().get());
            }
            s.m_WaypointEdit.Reset();
            s.m_DraggingWaypointIndex = -1;
        }
        else if (event.type == SDL_EVENT_KEY_DOWN
               && event.key.key == SDLK_ESCAPE
               && s.m_ColliderDraw.m_Active)
        {
            // Cancel -- restore whatever shape the entity had before
            // this mode started.
            if (auto collider = s.m_SceneManager.GetRegistry().GetComponent<Collider>(s.m_ColliderDraw.m_Entity))
            {
                collider.Value().get().m_LocalBounds = s.m_ColliderDraw.m_Snapshot;
            }
            s.m_ColliderDraw = ColliderDrawState{};
            s.m_ColliderDragging = false;
        }
        else if (int const action = event.type == SDL_EVENT_KEY_DOWN ? BoundAction(s, event.key) : -1;
                 action >= 0 && ShortcutAllowed(s.m_Prefs.m_Keys[static_cast<std::size_t>(action)]))
        {
            switch (static_cast<EditorAction>(action))
            {
                case EditorAction::SaveScene:         SaveActiveSceneNow(s); break;
                case EditorAction::SaveProject:       SaveProjectNow(s); break;
                case EditorAction::Compile:           s.m_PendingCppAction = CppAction::Compile; break;
                case EditorAction::Run:               s.m_PendingCppAction = CppAction::Run; break;
                case EditorAction::CompileAndRun:     s.m_PendingCppAction = CppAction::CompileAndRun; break;
                case EditorAction::Deselect:          s.m_SelectedEntity = asge::ecs::Entity::Null(); break;
                case EditorAction::ResetView:         s.m_VideoSys.GetRenderer().SetCamera(asge::video::Camera{}); break;
                case EditorAction::ZoomIn:            ZoomCameraAt(s, kZoomStep, ViewportCenter(s)); break;
                case EditorAction::ZoomOut:           ZoomCameraAt(s, 1.0f / kZoomStep, ViewportCenter(s)); break;
                case EditorAction::FrameSelected:     FrameSelected(s); break;
                case EditorAction::ToggleBuildOutput: s.m_ShowBuildOutput = !s.m_ShowBuildOutput; break;
                case EditorAction::ToggleBottomPanel:
                {
                    auto layout = GetBottomPanelLayout();
                    layout.m_Minimized = !layout.m_Minimized;
                    SetBottomPanelLayout(layout);
                    break;
                }
                case EditorAction::NewQuestSet:       AskNewQuestSet(s.m_Window); break;
                case EditorAction::OpenQuestSet:      AskOpenQuestSet(s.m_Window); break;
                case EditorAction::OpenQuestEditor:   s.m_ShowQuestEditor = true; break;
                default: s.m_KeyAction = static_cast<EditorAction>(action); break;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_WHEEL && !ImGui::GetIO().WantCaptureMouse)
        {
            // Anchored on the cursor, so scrolling near an edge complements
            // the middle-drag pan instead of fighting it.
            ZoomCameraAt(s, event.wheel.y > 0.0f ? kZoomStep : 1.0f / kZoomStep,
                          { event.wheel.mouse_x, event.wheel.mouse_y } );
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
               && event.button.button == SDL_BUTTON_MIDDLE
               && !ImGui::GetIO().WantCaptureMouse)
        {
            s.m_PanningCamera = true;
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_MIDDLE)
        {
            s.m_PanningCamera = false;
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
               && event.button.button == SDL_BUTTON_RIGHT
               && !ImGui::GetIO().WantCaptureMouse
               && s.m_WaypointEdit.m_Active)
        {
            // Right-click removes the waypoint under the cursor, if any.
            asge::math::Float2 const screenPos{ event.button.x, event.button.y };
            auto route = s.m_SceneManager.GetRegistry().GetComponent<Transform>(s.m_WaypointEdit.m_Entity);
            if (auto pf = s.m_SceneManager.GetRegistry().GetComponent<Path>(s.m_WaypointEdit.m_Entity); pf && route)
            {
                auto& waypoints = pf.Value().get().m_Waypoints;
                int const hitIndex = PickWaypointAt(s.m_VideoSys.GetRenderer(), route.Value().get(), waypoints, screenPos);
                if (hitIndex > 0) // waypoint 0 is locked to the route origin, never removed
                {
                    waypoints.erase(waypoints.begin() + hitIndex);
                    s.m_WaypointEdit.m_SelectedIndex = -1;
                    if (s.m_DraggingWaypointIndex == hitIndex) s.m_DraggingWaypointIndex = -1;
                    else if (s.m_DraggingWaypointIndex > hitIndex) --s.m_DraggingWaypointIndex;
                    RebuildPath(pf.Value().get());
                    MarkActiveSceneDirty(s.m_CurrentProject);
                }
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
               && event.button.button == SDL_BUTTON_LEFT
               && !ImGui::GetIO().WantCaptureMouse)
        {
            asge::math::Float2 const screenPos{ event.button.x, event.button.y };

            if (s.m_WaypointEdit.m_Active)
            {
                // Phase 12: a click in this mode either grabs an
                // existing waypoint for dragging (landing on one) or
                // appends a new one -- the target stays fixed for the
                // whole mode, so this never touches selectedEntity/
                // draggingEntity.
                auto route = s.m_SceneManager.GetRegistry().GetComponent<Transform>(s.m_WaypointEdit.m_Entity);
                if (auto pf = s.m_SceneManager.GetRegistry().GetComponent<Path>(s.m_WaypointEdit.m_Entity); pf && route)
                {
                    auto& waypoints = pf.Value().get().m_Waypoints;
                    int const hitIndex = PickWaypointAt(s.m_VideoSys.GetRenderer(), route.Value().get(), waypoints, screenPos);
                    if (hitIndex > 0)
                    {
                        s.m_DraggingWaypointIndex = hitIndex; // waypoint 0 is locked, so never grabbed
                        s.m_WaypointEdit.m_SelectedIndex = hitIndex;
                    }
                    else if (hitIndex == 0)
                    {
                        // Clicking the locked origin neither drags nor adds a point on top of it.
                        s.m_WaypointEdit.m_SelectedIndex = 0;
                    }
                    else
                    {
                        auto const worldPos = asge::video::ScreenToWorld(
                            s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(), screenPos);
                        auto const previousWorld = waypoints.empty()
                            ? std::optional<asge::math::Float2>{}
                            : std::optional<asge::math::Float2>{PathLocalToWorld(route.Value().get(), waypoints.back())};
                        auto const snapped = SnapWaypointWorld(
                            worldPos, previousWorld, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0,
                            s.m_WaypointEdit.m_SnapToGrid, s.m_GridSpacing);
                        waypoints.push_back(PathWorldToLocal(route.Value().get(), snapped));
                        s.m_WaypointEdit.m_SelectedIndex = static_cast<int>(waypoints.size()) - 1;
                        RebuildPath(pf.Value().get());
                        MarkActiveSceneDirty(s.m_CurrentProject);
                    }
                }
            }
            else if (s.m_ColliderDraw.m_Active)
            {
                // Phase 12 step 4: starts the drag at the click point,
                // with a zero-size shape immediately so there's visible
                // feedback even before any motion -- SDL_EVENT_MOUSE_MOTION
                // below grows it as the mouse moves.
                s.m_ColliderDragging = true;
                s.m_ColliderDragStartWorld = asge::video::ScreenToWorld(
                    s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(), screenPos);
                if (auto collider = s.m_SceneManager.GetRegistry().GetComponent<Collider>(s.m_ColliderDraw.m_Entity))
                {
                    auto const origin = EntityOrigin(s, s.m_ColliderDraw.m_Entity);
                    auto& bounds = collider.Value().get().m_LocalBounds;
                    if (auto* rect = std::get_if<asge::math::Rect>(&bounds))
                    {
                        rect->m_X = s.m_ColliderDragStartWorld.x() - origin.x();
                        rect->m_Y = s.m_ColliderDragStartWorld.y() - origin.y();
                        rect->m_Width = 0.0f;
                        rect->m_Height = 0.0f;
                    }
                    else if (auto* circle = std::get_if<asge::math::Circle>(&bounds))
                    {
                        circle->m_Center = asge::math::Float2{
                            s.m_ColliderDragStartWorld.x() - origin.x(), s.m_ColliderDragStartWorld.y() - origin.y() };
                        circle->m_Radius = 0.0f;
                    }
                }
            }
            else
            {
                // Gizmo arms take priority over picking a (possibly
                // different) entity underneath them.
                auto const hitAxis = HitTestGizmo(
                    s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, screenPos);
                if (hitAxis != GizmoAxis::None)
                {
                    s.m_DraggingEntity = s.m_SelectedEntity;
                    s.m_DragAxis = hitAxis;
                }
                else
                {
                    // Screen->world via the renderer's own camera/viewport
                    // math (asge::video::ScreenToWorld), not a re-derived inverse.
                    auto const worldPos = asge::video::ScreenToWorld(
                        s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(), screenPos);
                    s.m_SelectedEntity = PickEntityAt(
                        s.m_SceneManager.GetRegistry(), worldPos,
                        CollectAdditiveEntities(s.m_SceneManager, s.m_CurrentProject ? &*s.m_CurrentProject : nullptr));

                    // Selecting an entity also grabs it for an unconstrained
                    // free-drag, in case the mouse moves before releasing.
                    s.m_DraggingEntity = s.m_SelectedEntity;
                    s.m_DragAxis = GizmoAxis::None;
                }
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        {
            s.m_DraggingEntity = asge::ecs::Entity::Null();
            s.m_DraggingWaypointIndex = -1;
            if (s.m_ColliderDragging)
            {
                // One-shot: a completed drag exits "Draw Collider" mode
                // automatically rather than staying open for another.
                s.m_ColliderDragging = false;
                MarkActiveSceneDirty(s.m_CurrentProject);
                s.m_ColliderDraw = ColliderDrawState{};
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION && s.m_DraggingEntity != asge::ecs::Entity::Null())
        {
            if (auto transformResult = s.m_SceneManager.GetRegistry().GetComponent<Transform>(s.m_DraggingEntity))
            {
                // xrel/yrel are already a screen-space delta; dividing by
                // zoom is the same scaling ScreenToWorld applies, without
                // needing two absolute ScreenToWorld calls to subtract.
                float const zoom = s.m_VideoSys.GetRenderer().GetCamera().m_Zoom;
                auto& t = transformResult.Value().get();
                if (!t.m_Locked) // locked entities are selectable but never dragged
                {
                    if (s.m_DragAxis != GizmoAxis::Y) t.m_LocalCoordinates.x() += event.motion.xrel / zoom;
                    if (s.m_DragAxis != GizmoAxis::X) t.m_LocalCoordinates.y() += event.motion.yrel / zoom;
                    t.m_Dirty = true;
                    MarkActiveSceneDirty(s.m_CurrentProject);
                }
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION && s.m_DraggingWaypointIndex >= 0)
        {
            auto route = s.m_SceneManager.GetRegistry().GetComponent<Transform>(s.m_WaypointEdit.m_Entity);
            if (auto pf = s.m_SceneManager.GetRegistry().GetComponent<Path>(s.m_WaypointEdit.m_Entity); pf && route)
            {
                auto& waypoints = pf.Value().get().m_Waypoints;
                if (s.m_DraggingWaypointIndex > 0 && s.m_DraggingWaypointIndex < static_cast<int>(waypoints.size()))
                {
                    // Follows the cursor in world space, stored back in the route's local space.
                    auto const worldPos = asge::video::ScreenToWorld(
                        s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(),
                        asge::math::Float2{event.motion.x, event.motion.y});
                    auto const previousWorld = PathLocalToWorld(
                        route.Value().get(), waypoints[static_cast<std::size_t>(s.m_DraggingWaypointIndex) - 1]);
                    auto const snapped = SnapWaypointWorld(
                        worldPos, previousWorld, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0,
                        s.m_WaypointEdit.m_SnapToGrid, s.m_GridSpacing);
                    waypoints[static_cast<std::size_t>(s.m_DraggingWaypointIndex)] = PathWorldToLocal(route.Value().get(), snapped);
                    RebuildPath(pf.Value().get());
                    MarkActiveSceneDirty(s.m_CurrentProject);
                }
            }
            else
            {
                s.m_DraggingWaypointIndex = -1;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION && s.m_ColliderDragging)
        {
            if (auto collider = s.m_SceneManager.GetRegistry().GetComponent<Collider>(s.m_ColliderDraw.m_Entity))
            {
                auto const worldPos = asge::video::ScreenToWorld(
                    s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(),
                    asge::math::Float2{ event.motion.x, event.motion.y });
                auto const origin = EntityOrigin(s, s.m_ColliderDraw.m_Entity);
                auto& bounds = collider.Value().get().m_LocalBounds;
                if (auto* rect = std::get_if<asge::math::Rect>(&bounds))
                {
                    float const startX = s.m_ColliderDragStartWorld.x() - origin.x();
                    float const startY = s.m_ColliderDragStartWorld.y() - origin.y();
                    float const curX = worldPos.x() - origin.x();
                    float const curY = worldPos.y() - origin.y();
                    rect->m_X = std::min(startX, curX);
                    rect->m_Y = std::min(startY, curY);
                    rect->m_Width = std::abs(curX - startX);
                    rect->m_Height = std::abs(curY - startY);
                }
                else if (auto* circle = std::get_if<asge::math::Circle>(&bounds))
                {
                    float const dx = worldPos.x() - s.m_ColliderDragStartWorld.x();
                    float const dy = worldPos.y() - s.m_ColliderDragStartWorld.y();
                    circle->m_Radius = std::sqrt(dx * dx + dy * dy);
                }
                MarkActiveSceneDirty(s.m_CurrentProject);
            }
            else
            {
                s.m_ColliderDragging = false;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION && s.m_PanningCamera)
        {
            // Content follows the cursor (the usual "hand tool" feel),
            // so the camera itself moves opposite the drag -- same
            // xrel/zoom scaling as the entity-drag branch above, just
            // applied to the camera's own position instead of an
            // entity's Transform.
            auto& videoRenderer = s.m_VideoSys.GetRenderer();
            auto camera = videoRenderer.GetCamera();
            camera.m_X -= event.motion.xrel / camera.m_Zoom;
            camera.m_Y -= event.motion.yrel / camera.m_Zoom;
            videoRenderer.SetCamera(camera);
        }
    }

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

    // Results queued by OnFileDialogResult (possibly from another thread)
    // are drained here, once per frame, on the main thread -- nothing
    // touches SceneManager/Registry/vfs/currentProject from the dialog
    // callback itself.
    {
        std::string chosenDir;
        if (DrainFileDialogResult(s.m_CreateProjectFolderDialogResult, chosenDir))
        {
            if (!chosenDir.empty()) s.m_CreateProjectFolder = chosenDir;
        }
    }
    {
        std::string chosenDir;
        if (DrainFileDialogResult(s.m_CppAsgeFolderDialogResult, chosenDir) && !chosenDir.empty())
        {
            std::snprintf(s.m_CppAsgeFolderBuf, sizeof(s.m_CppAsgeFolderBuf), "%s", chosenDir.c_str());
        }
    }
    {
        std::string chosenPath;
        if (DrainFileDialogResult(s.m_SaveProjectAsDialogResult, chosenPath))
        {
            fs::path path = chosenPath;
            if (path.filename().empty())
            {
                LOG_WARNING("Save As dialog returned no filename -- project not saved");
            }
            else if (s.m_CurrentProject)
            {
                if (path.extension().empty()) path += ".asgeproject";
                fs::path const newDir = path.parent_path();

                // Layer previews are tagged with their old paths -- reloaded under the new ones below.
                UnloadAdditiveScenes(*s.m_CurrentProject, s.m_SceneManager);

                // The active scene is the only one that can have live
                // unsaved edits (nothing inactive is ever mutable
                // through the UI) -- save it straight to its new
                // location; every other scene's on-disk file is already
                // current, so just copy it there instead.
                for (std::size_t i = 0; i < s.m_CurrentProject->m_Scenes.size(); ++i)
                {
                    auto& scene = s.m_CurrentProject->m_Scenes[i];
                    fs::path const newScenePath = newDir / scene.m_Path.filename();
                    bool ok = true;
                    if (static_cast<int>(i) == s.m_CurrentProject->m_ActiveSceneIndex)
                    {
                        auto const r = SaveSceneWithGroups( s.m_SceneManager, newScenePath );
                        if (!r) { r.LogError(); ok = false; }
                        else
                        {
                            scene.m_Dirty = false;
                            RenameActiveSceneWithGroups(s.m_SceneManager, newScenePath.string());
                        }
                    }
                    else
                    {
                        auto const r = asge::filesystem::Copy(scene.m_Path, newScenePath);
                        if (!r) { r.LogError(); ok = false; }
                        else if (std::error_code groupsEc; fs::exists(GroupsFilePath(scene.m_Path), groupsEc))
                        {
                            fs::copy_file(GroupsFilePath(scene.m_Path), GroupsFilePath(newScenePath),
                                          fs::copy_options::overwrite_existing, groupsEc);
                        }
                    }
                    if (ok) scene.m_Path = newScenePath;
                }

                s.m_CurrentProject->m_FilePath = path;
                LoadActiveScreenLayers(*s.m_CurrentProject, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer());
                auto const saveResult = SaveProject(
                    s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
                if (!saveResult) saveResult.LogError();
                else LOG_INFO("Project saved to ", path.string());
                UpdateWindowTitle(s.m_Window, &*s.m_CurrentProject);
            }
        }
    }
    {
        std::string chosenPath;
        if (DrainFileDialogResult(s.m_OpenProjectDialogResult, chosenPath))
        {
            if (chosenPath.empty())
            {
                LOG_WARNING("Open dialog returned no file -- nothing loaded");
            }
            else
            {
                fs::path const path = chosenPath;

                // Save whatever's currently open first, same as Create
                // a Project.
                if (s.m_CurrentProject)
                {
                    if (s.m_CurrentProject->m_ActiveSceneIndex >= 0)
                    {
                        auto& active = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
                        if (active.m_Dirty)
                        {
                            auto const r = SaveSceneWithGroups( s.m_SceneManager, active.m_Path );
                            if (r) active.m_Dirty = false; else r.LogError();
                        }
                    }
                    auto const r = SaveProject(
                        s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
                    if (!r) r.LogError();
                }
                s.m_SceneManager.UnloadScene();
                if (s.m_CurrentProject) UnloadAdditiveScenes(*s.m_CurrentProject, s.m_SceneManager);
                s.m_SceneManager.ClearCache();
                ClearAllGroups();

                Project loaded;
                auto const loadResult = LoadProject(s.m_Vfs, path, loaded, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
                if (!loadResult)
                {
                    loadResult.LogError();
                }
                else
                {
                    s.m_CurrentProject = std::move(loaded);
                    s.m_SelectedEntity = asge::ecs::Entity::Null();
                    ResetEntityDisplayIds();
                    LOG_INFO("Project loaded from ", path.string());
                    PushRecentProject(s.m_Prefs, path);
                    SaveEditorPrefsNow(s);
                    UpdateWindowTitle(s.m_Window, &*s.m_CurrentProject);
                    if (int const first = FirstPrimaryScene(*s.m_CurrentProject); first >= 0)
                    {
                        SwitchToScene(
                            *s.m_CurrentProject, first, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SelectedEntity);
                    }
                }
            }
        }
    }
    {
        std::string chosenPath;
        if (DrainFileDialogResult(s.m_OpenSceneDialogResult, chosenPath))
        {
            if (chosenPath.empty())
            {
                LOG_WARNING("Open Scene dialog returned no file -- nothing loaded");
            }
            else if (s.m_CurrentProject)
            {
                fs::path const path = chosenPath;
                int existingIndex = -1;
                for (std::size_t i = 0; i < s.m_CurrentProject->m_Scenes.size(); ++i)
                {
                    if (s.m_CurrentProject->m_Scenes[i].m_Path == path) { existingIndex = static_cast<int>(i); break; }
                }
                if (existingIndex < 0)
                {
                    s.m_CurrentProject->m_Scenes.push_back(ProjectScene{ path.stem().string(), path, false });
                    existingIndex = static_cast<int>(s.m_CurrentProject->m_Scenes.size()) - 1;
                }
                SwitchToScene(
                    *s.m_CurrentProject, existingIndex, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SelectedEntity);
                LOG_INFO("Scene opened from ", path.string());
            }
        }
    }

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
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::BeginMenu("New"))
            {
                if (ImGui::MenuItem("Create a Project...", KeyHint(s, EditorAction::NewProject).c_str())) s.m_OpenCreateProjectModal = true;
                if (!s.m_HasProject) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Create a Scene...", KeyHint(s, EditorAction::NewScene).c_str())) s.m_OpenCreateSceneModal = true;
                if (!s.m_HasProject) ImGui::EndDisabled();
                ImGui::EndMenu();
            }
            ImGui::Separator();

            if (!s.m_HasProject) ImGui::BeginDisabled();
            // A project always has a real m_FilePath the moment it
            // exists (Create a Project auto-saves it immediately), so
            // unlike Scene's Save this never needs a Save-As fallback.
            if (ImGui::MenuItem("Save", KeyHint(s, EditorAction::SaveProject).c_str())) SaveProjectNow(s);
            if (ImGui::MenuItem("Save As...", KeyHint(s, EditorAction::SaveProjectAs).c_str())) s.m_OpenSaveProjectAsDialog = true;
            if (!s.m_HasProject) ImGui::EndDisabled();

            ImGui::Separator();
            if (!s.m_HasActiveScene) ImGui::BeginDisabled();
            if (ImGui::MenuItem("Save Scene", KeyHint(s, EditorAction::SaveScene).c_str())) SaveActiveSceneNow(s);
            if (!s.m_HasActiveScene) ImGui::EndDisabled();

            ImGui::Separator();
            if (ImGui::MenuItem("Open...", KeyHint(s, EditorAction::OpenProject).c_str())) s.m_OpenOpenProjectDialog = true;
            if (ImGui::BeginMenu("Open Recent", !s.m_Prefs.m_RecentProjects.empty()))
            {
                for (auto const& recent : s.m_Prefs.m_RecentProjects)
                {
                    std::error_code existsError;
                    if (ImGui::MenuItem(recent.string().c_str(), nullptr, false, fs::exists(recent, existsError))) s.m_OpenRecentPath = recent;
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Clear Recent")) s.m_Prefs.m_RecentProjects.clear();
                ImGui::EndMenu();
            }
            if (!s.m_HasProject) ImGui::BeginDisabled();
            if (ImGui::MenuItem("Open Scene...", KeyHint(s, EditorAction::OpenScene).c_str())) s.m_OpenOpenSceneDialog = true;
            if (!s.m_HasProject) ImGui::EndDisabled();

            ImGui::Separator();
            if (ImGui::MenuItem("Preferences...", KeyHint(s, EditorAction::Preferences).c_str())) s.m_OpenPrefsModal = true;

            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View"))
        {
            // Grid spacing/target window size are project-level [View]
            // data (see SaveProject) -- nowhere for either to actually
            // persist to without an active project.
            if (!s.m_HasProject) ImGui::BeginDisabled();
            if (ImGui::MenuItem("Grid")) s.m_OpenGridModal = true;
            if (ImGui::MenuItem("Game Window")) s.m_OpenGameWindowModal = true;
            if (!s.m_HasProject) ImGui::EndDisabled();
            ImGui::Separator();
            if (ImGui::MenuItem("Reset View", KeyHint(s, EditorAction::ResetView).c_str())) s.m_VideoSys.GetRenderer().SetCamera(asge::video::Camera{});
            if (ImGui::MenuItem("Frame Selected", KeyHint(s, EditorAction::FrameSelected).c_str(), false, s.m_SelectedEntity != asge::ecs::Entity::Null())) FrameSelected(s);
            if (ImGui::MenuItem("Zoom In", KeyHint(s, EditorAction::ZoomIn).c_str())) ZoomCameraAt(s, kZoomStep, ViewportCenter(s));
            if (ImGui::MenuItem("Zoom Out", KeyHint(s, EditorAction::ZoomOut).c_str())) ZoomCameraAt(s, 1.0f / kZoomStep, ViewportCenter(s));
            if (ImGui::MenuItem("Bottom Panel", KeyHint(s, EditorAction::ToggleBottomPanel).c_str(), !GetBottomPanelLayout().m_Minimized))
            {
                auto layout = GetBottomPanelLayout();
                layout.m_Minimized = !layout.m_Minimized;
                SetBottomPanelLayout(layout);
            }
            ImGui::Separator();
            // Rename/Delete only raise flags: their modals are opened and drawn at top level below.
            if (ImGui::BeginMenu("Scene", s.m_HasActiveScene))
            {
                auto& activeScene = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
                ImGui::TextDisabled("%zu entities", s.m_SceneManager.ActiveEntities().size());
                if (ImGui::MenuItem("Rename Scene...")) s.m_OpenRenameSceneModal = true;
                if (ImGui::BeginMenu("Kind"))
                {
                    for (auto const kind : { SceneKind::Screen, SceneKind::Overlay, SceneKind::Layer })
                    {
                        bool const keepsMain = kind == SceneKind::Screen || !activeScene.m_IsMain; // the main scene stays a screen
                        if (!ImGui::MenuItem(SceneKindName(kind), SceneKindHint(kind), activeScene.m_Kind == kind, keepsMain)) continue;
                        activeScene.m_Kind = kind;
                        SaveProjectNow(s);
                        SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Set Main Scene", nullptr, activeScene.m_IsMain, !activeScene.m_IsMain && activeScene.m_Kind == SceneKind::Screen))
                {
                    for (auto& scene : s.m_CurrentProject->m_Scenes) scene.m_IsMain = false;
                    activeScene.m_IsMain = true;
                }
                if (ImGui::MenuItem("Delete Scene...")) s.m_OpenDeleteSceneModal = true;

                // The layers this screen shows: attaching one previews it here (read-only) and has the C++ project add it to the screen.
                if (ImGui::BeginMenu("Layers", activeScene.m_Kind == SceneKind::Screen))
                {
                    bool anyLayer = false;
                    for (auto& scene : s.m_CurrentProject->m_Scenes)
                    {
                        if (scene.m_Kind != SceneKind::Layer) continue;
                        anyLayer = true;

                        auto const attached = std::find(activeScene.m_Layers.begin(), activeScene.m_Layers.end(), scene.m_Name);
                        bool const isAttached = attached != activeScene.m_Layers.end();
                        if (!ImGui::MenuItem(scene.m_Name.c_str(), nullptr, isAttached)) continue;

                        if (isAttached)
                        {
                            s.m_SceneManager.UnloadAdditiveScene(scene.m_Path.string());
                            scene.m_Additive = false;
                            activeScene.m_Layers.erase(attached);
                        }
                        else
                        {
                            activeScene.m_Layers.push_back(scene.m_Name);
                            scene.m_Additive = LoadAdditiveScene(scene, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer());
                        }
                        SaveProjectNow(s);
                        SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
                    }
                    if (!anyLayer) ImGui::TextDisabled("No layer scenes yet (set a scene's Kind to Layer)");
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Designer"))
        {
            if (ImGui::BeginMenu("Quest"))
            {
                if (ImGui::MenuItem("New Quest Set...", KeyHint(s, EditorAction::NewQuestSet).c_str())) AskNewQuestSet(s.m_Window);
                if (ImGui::MenuItem("Open Quest Set...", KeyHint(s, EditorAction::OpenQuestSet).c_str())) AskOpenQuestSet(s.m_Window);
                if (ImGui::MenuItem("Save All", nullptr, false, HasQuestSet())) SaveAllQuests();
                ImGui::Separator();
                if (ImGui::MenuItem("Quest Editor", KeyHint(s, EditorAction::OpenQuestEditor).c_str(), s.m_ShowQuestEditor, HasQuestSet())) s.m_ShowQuestEditor = !s.m_ShowQuestEditor;

                // The game loads this set at startup; the generated C++ project registers its quest types first
                auto const virtualSet = HasQuestSet() ? s.m_Vfs.ToVirtualPath(QuestSetPath()) : asge::Result<std::string>::Err(std::make_error_code(std::errc::no_such_file_or_directory));
                bool const isProjectSet = s.m_CurrentProject && virtualSet && s.m_CurrentProject->m_QuestSet == virtualSet.Value();
                if (ImGui::MenuItem("Use as Project Quest Set", nullptr, isProjectSet, s.m_CurrentProject && virtualSet))
                {
                    s.m_CurrentProject->m_QuestSet = isProjectSet ? std::string{} : virtualSet.Value();
                    SaveProjectNow(s);
                    SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("C++ Project"))
        {
            if (!s.m_HasProject || s.m_CppLinked) ImGui::BeginDisabled();
            if (ImGui::MenuItem("New C++ Project...")) s.m_OpenCppProjectModal = true;
            if (!s.m_HasProject || s.m_CppLinked) ImGui::EndDisabled();

            if (!s.m_CppLinked) ImGui::BeginDisabled();
            if (ImGui::MenuItem("Update C++ Project")) SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
            if (ImGui::MenuItem("Delete C++ Project...") ) s.m_OpenDeleteCppModal = true;
            if (ImGui::MenuItem("Open in VSCode"))
            {
                auto const folder = s.m_CurrentProject->m_FilePath.parent_path();
                if (!OpenInVSCode(folder)) LOG_ERROR("Could not open VSCode (is `code` on the PATH?) for ", folder.string());
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Toolchain"))
            {
                auto const selectToolchain = [&](std::string const& inId)
                {
                    if (inId == s.m_Prefs.m_Toolchain) return;
                    if (std::filesystem::exists(CppBuildDir(s.m_CurrentProject->m_FilePath)))
                    {
                        s.m_PendingToolchainId = inId;
                        s.m_OpenToolchainModal = true;
                    }
                    else SetToolchain(s, inId);
                };

                if (ImGui::MenuItem("Default (CMake decides)", nullptr, s.m_Prefs.m_Toolchain.empty())) selectToolchain("");
                for (auto const& toolchain : s.m_Toolchains)
                {
                    if (!toolchain.m_Usable) ImGui::BeginDisabled();
                    if (ImGui::MenuItem(toolchain.m_Name.c_str(), nullptr, toolchain.m_Id == s.m_Prefs.m_Toolchain)) selectToolchain(toolchain.m_Id);
                    if (!toolchain.m_Usable)
                    {
                        ImGui::EndDisabled();
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", toolchain.m_Reason.c_str());
                    }
                }
                bool const scanning = s.m_ToolchainScan.valid();
                if (scanning) ImGui::TextDisabled("Scanning...");
                ImGui::Separator();
                if (scanning) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Rescan")) s.m_ToolchainScan = std::async(std::launch::async, ScanToolchains);
                if (scanning) ImGui::EndDisabled();
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Build Output", KeyHint(s, EditorAction::ToggleBuildOutput).c_str(), s.m_ShowBuildOutput)) s.m_ShowBuildOutput = !s.m_ShowBuildOutput;
            auto const cppState = s.m_CppBuild.GetState();
            if (cppState != CppBuild::State::Idle) ImGui::BeginDisabled();
            if (ImGui::MenuItem("Compile", KeyHint(s, EditorAction::Compile).c_str())) s.m_PendingCppAction = CppAction::Compile;
            if (ImGui::MenuItem("Run", KeyHint(s, EditorAction::Run).c_str())) s.m_PendingCppAction = CppAction::Run;
            if (ImGui::MenuItem("Compile and Run", KeyHint(s, EditorAction::CompileAndRun).c_str())) s.m_PendingCppAction = CppAction::CompileAndRun;
            if (cppState != CppBuild::State::Idle) ImGui::EndDisabled();
            if (cppState != CppBuild::State::Idle)
            {
                ImGui::TextDisabled(cppState == CppBuild::State::Building ? "Building..." : "Running...");
            }
            if (!s.m_CppLinked) ImGui::EndDisabled();
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    if (!s.m_OpenRecentPath.empty())
    {
        // Same path as File > Open...: handled when the result is drained next frame.
        std::lock_guard const lock(s.m_OpenProjectDialogResult.m_Mutex);
        s.m_OpenProjectDialogResult.m_Ready = true;
        s.m_OpenProjectDialogResult.m_Accepted = true;
        s.m_OpenProjectDialogResult.m_Path = s.m_OpenRecentPath.string();
    }

    if (s.m_PendingCppAction != CppAction::None)
    {
        auto const action = std::exchange(s.m_PendingCppAction, CppAction::None);
        if (s.m_CppLinked && s.m_CppBuild.GetState() == CppBuild::State::Idle)
        {
            ClearBuildOutput();
            s.m_ShowBuildOutput = true;
            if (action == CppAction::Compile) s.m_CppBuild.Compile(s.m_CurrentProject->m_FilePath, ChosenConfigureArgs(s));
            else if (action == CppAction::Run) s.m_CppBuild.Run(s.m_CurrentProject->m_FilePath);
            else if (action == CppAction::CompileAndRun) s.m_CppBuild.CompileAndRun(s.m_CurrentProject->m_FilePath, ChosenConfigureArgs(s));
        }
    }

    // OpenPopup deferred to here (same ID-stack depth BeginPopupModal
    // itself is called at) rather than issued from inside a menu above
    // -- calling it from inside BeginMenu/EndMenu hashes to a different
    // ID and the popup silently never opens, same gotcha the native
    // dialogs below avoid via their own openXDialog bools.
    if (s.m_OpenRenameSceneModal)
    {
        std::snprintf(s.m_SceneNameBuf, sizeof(s.m_SceneNameBuf), "%s",
            s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex].m_Name.c_str());
        ImGui::OpenPopup("Rename Scene");
    }
    if (s.m_OpenDeleteSceneModal) ImGui::OpenPopup("Delete Scene?");
    if (s.m_OpenGridModal)
    {
        s.m_DraftGridSpacing = s.m_GridSpacing;
        ImGui::OpenPopup("Grid Settings");
    }
    if (s.m_OpenGameWindowModal)
    {
        s.m_DraftTargetWidth = s.m_TargetGameWidth;
        s.m_DraftTargetHeight = s.m_TargetGameHeight;
        s.m_DraftTargetFps = s.m_TargetGameFps;
        ImGui::OpenPopup("Game Window Settings");
    }
    if (s.m_OpenCppProjectModal) ImGui::OpenPopup("New C++ Project");
    if (s.m_OpenPrefsModal)
    {
        s.m_DraftPrefs = s.m_Prefs;
        s.m_RebindAction = -1;
        ImGui::OpenPopup("Preferences");
    }
    if (s.m_OpenDeleteCppModal && s.m_CppBuild.GetState() == CppBuild::State::Idle)
    {
        s.m_DeleteCppError.clear();
        ImGui::OpenPopup("Delete C++ Project");
    }
    if (s.m_OpenToolchainModal)
    {
        s.m_ToolchainSwitchError.clear();
        ImGui::OpenPopup("Switch Toolchain");
        s.m_OpenToolchainModal = false;
    }
    if (s.m_OpenCreateProjectModal)
    {
        s.m_CreateProjectNameBuf[0] = '\0';
        s.m_CreateProjectFolder.clear();
        s.m_CreateProjectGrid = s.m_GridSpacing;
        s.m_CreateProjectWidth = s.m_TargetGameWidth;
        s.m_CreateProjectHeight = s.m_TargetGameHeight;
        s.m_CreateProjectFps = s.m_TargetGameFps;
        ImGui::OpenPopup("Create a Project");
    }
    if (s.m_OpenCreateSceneModal && s.m_CurrentProject)
    {
        s.m_CreateSceneNameBuf[0] = '\0';
        s.m_CreateSceneKind = SceneKind::Screen;
        s.m_CreateScenePlaceholder = "Scene #" + std::to_string(s.m_CurrentProject->m_Scenes.size());
        ImGui::OpenPopup("Create a Scene");
    }

    if (ImGui::BeginPopupModal("Grid Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::DragFloat("Grid Spacing", &s.m_DraftGridSpacing, 1.0f, 5.0f, 500.0f);
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup(); // discards the draft
        ImGui::SameLine();
        if (ImGui::Button("Apply"))
        {
            s.m_GridSpacing = s.m_DraftGridSpacing;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Game Window Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::DragInt("Target Width", &s.m_DraftTargetWidth, 1.0f, 64, 7680);
        ImGui::DragInt("Target Height", &s.m_DraftTargetHeight, 1.0f, 64, 4320);
        ImGui::DragInt("Target FPS", &s.m_DraftTargetFps, 1.0f, 1, 1000);
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup(); // discards the draft
        ImGui::SameLine();
        if (ImGui::Button("Apply"))
        {
            s.m_TargetGameWidth = s.m_DraftTargetWidth;
            s.m_TargetGameHeight = s.m_DraftTargetHeight;
            s.m_TargetGameFps = s.m_DraftTargetFps;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Create a Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::InputTextWithHint(
            "Project Name", "New Project", s.m_CreateProjectNameBuf, sizeof(s.m_CreateProjectNameBuf));
        ImGui::Text(
            "Folder: %s", s.m_CreateProjectFolder.empty() ? "(none)" : s.m_CreateProjectFolder.string().c_str());
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) s.m_OpenCreateProjectFolderDialog = true;
        ImGui::DragFloat("Grid Size", &s.m_CreateProjectGrid, 1.0f, 5.0f, 500.0f);
        static constexpr struct { char const* name; int w, h; } kResolutions[] = {
            {"1280 x 720 (HD)", 1280, 720}, {"1600 x 900", 1600, 900}, {"1920 x 1080 (Full HD)", 1920, 1080},
            {"2560 x 1440 (QHD)", 2560, 1440}, {"3840 x 2160 (4K)", 3840, 2160}, {"640 x 360", 640, 360},
            {"800 x 600", 800, 600}, {"1024 x 768", 1024, 768}};
        char const* resolutionPreview = "Custom";
        for (auto const& r : kResolutions)
            if (r.w == s.m_CreateProjectWidth && r.h == s.m_CreateProjectHeight) resolutionPreview = r.name;
        if (ImGui::BeginCombo("Resolution", resolutionPreview))
        {
            for (auto const& r : kResolutions)
                if (ImGui::Selectable(r.name, r.w == s.m_CreateProjectWidth && r.h == s.m_CreateProjectHeight))
                {
                    s.m_CreateProjectWidth = r.w;
                    s.m_CreateProjectHeight = r.h;
                }
            ImGui::EndCombo();
        }
        ImGui::DragInt("Game Window Width", &s.m_CreateProjectWidth, 1.0f, 64, 7680);
        ImGui::DragInt("Game Window Height", &s.m_CreateProjectHeight, 1.0f, 64, 4320);
        ImGui::DragInt("Target FPS", &s.m_CreateProjectFps, 1.0f, 1, 1000);

        bool const canCreate = !s.m_CreateProjectFolder.empty();
        if (!canCreate) ImGui::BeginDisabled();
        if (ImGui::Button("Create"))
        {
            std::string const name =
                s.m_CreateProjectNameBuf[0] != '\0' ? std::string(s.m_CreateProjectNameBuf) : std::string("New Project");

            // Save whatever project is currently open first -- its
            // dirty scene (there can be at most one, the active one)
            // plus the project file itself.
            if (s.m_CurrentProject)
            {
                if (s.m_CurrentProject->m_ActiveSceneIndex >= 0)
                {
                    auto& active = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
                    if (active.m_Dirty)
                    {
                        auto const r = SaveSceneWithGroups( s.m_SceneManager, active.m_Path );
                        if (r) active.m_Dirty = false; else r.LogError();
                    }
                }
                auto const r = SaveProject(
                    s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
                if (!r) r.LogError();
            }

            // Clear out the entire editor.
            s.m_SceneManager.UnloadScene();
            s.m_SceneManager.ClearCache();
                ClearAllGroups();
            auto const mountsCopy = s.m_Vfs.ListMounts();
            for (auto const& mount : mountsCopy)
            {
                if (auto r = s.m_Vfs.Unmount(mount.m_VirtualRoot, mount.m_RealDirectory.string()); !r) r.LogError();
            }
            ClearKnownAssets();
            s.m_SelectedEntity = asge::ecs::Entity::Null();
            s.m_SelectedAsset = AssetPick{};
            ResetEntityDisplayIds();

            s.m_GridSpacing = s.m_CreateProjectGrid;
            s.m_TargetGameWidth = s.m_CreateProjectWidth;
            s.m_TargetGameHeight = s.m_CreateProjectHeight;
            s.m_TargetGameFps = s.m_CreateProjectFps;

            Project newProject;
            newProject.m_FilePath = s.m_CreateProjectFolder / (name + ".asgeproject");
            s.m_CurrentProject = std::move(newProject);

            // Every fresh project starts with one scene, not none.
            CreateSceneInProject(*s.m_CurrentProject, "Empty Scene", s.m_SceneManager);
            s.m_SelectedEntity = asge::ecs::Entity::Null();
            ResetEntityDisplayIds();

            auto const saveResult = SaveProject(
                s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps);
            if (!saveResult) saveResult.LogError();
            else LOG_INFO("Project created at ", s.m_CurrentProject->m_FilePath.string());
            PushRecentProject(s.m_Prefs, s.m_CurrentProject->m_FilePath);
            SaveEditorPrefsNow(s);
            UpdateWindowTitle(s.m_Window, &*s.m_CurrentProject);

            ImGui::CloseCurrentPopup();
        }
        if (!canCreate) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Delete C++ Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (s.m_CurrentProject)
        {
            ImGui::TextUnformatted("This permanently deletes the C++ project folder, including the state code you wrote:");
            ImGui::TextUnformatted(CppProjectDir(s.m_CurrentProject->m_FilePath).string().c_str());
            ImGui::TextUnformatted("Scenes, assets and the ASGE project are not touched. This cannot be undone.");
        }
        if (!s.m_DeleteCppError.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", s.m_DeleteCppError.c_str());

        bool const busy = s.m_CppBuild.GetState() != CppBuild::State::Idle;
        if (busy) ImGui::BeginDisabled();
        if (ImGui::Button("Delete") && s.m_CurrentProject)
        {
            auto const result = DeleteCppProject(s.m_CurrentProject->m_FilePath);
            if (result)
            {
                LOG_INFO("C++ project deleted: ", CppProjectDir(s.m_CurrentProject->m_FilePath).string());
                ImGui::CloseCurrentPopup();
            }
            else
            {
                s.m_DeleteCppError = "Could not delete it: " + result.Code().message() + ". Close VS Code or anything else using it and try again.";
                LOG_ERROR(s.m_DeleteCppError);
            }
        }
        if (busy) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Switch Toolchain", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("CMake cannot reuse a build folder made with another toolchain.");
        ImGui::TextUnformatted("Switching deletes code/build; the next Compile rebuilds it from scratch.");
        if (!s.m_ToolchainSwitchError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", s.m_ToolchainSwitchError.c_str());
        }
        bool const busy = s.m_CppBuild.GetState() != CppBuild::State::Idle;
        if (busy) ImGui::BeginDisabled();
        if (ImGui::Button("Switch") && s.m_CurrentProject && s.m_PendingToolchainId)
        {
            std::error_code removeError;
            std::filesystem::remove_all(CppBuildDir(s.m_CurrentProject->m_FilePath), removeError);
            if (removeError)
            {
                s.m_ToolchainSwitchError = "Could not delete code/build: " + removeError.message()
                    + ". Close VS Code or anything else using it and try again.";
                LOG_ERROR(s.m_ToolchainSwitchError);
            }
            else
            {
                SetToolchain(s, *s.m_PendingToolchainId);
                s.m_PendingToolchainId.reset();
                ImGui::CloseCurrentPopup();
            }
        }
        if (busy) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            s.m_PendingToolchainId.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::SeparatorText("Appearance");
        ImGui::SliderFloat("UI Scale", &s.m_DraftPrefs.m_UiScale, 0.5f, 3.0f, "%.2f");
        int theme = static_cast<int>(s.m_DraftPrefs.m_Theme);
        if (ImGui::Combo("Theme", &theme, "Dark\0Light\0Classic\0")) s.m_DraftPrefs.m_Theme = static_cast<EditorTheme>(theme);

        ImGui::SeparatorText("Editor");
        ImGui::InputInt("Autosave (seconds)", &s.m_DraftPrefs.m_AutosaveSeconds);
        s.m_DraftPrefs.m_AutosaveSeconds = std::max(5, s.m_DraftPrefs.m_AutosaveSeconds);
        ImGui::Text("Toolchain: %s", s.m_Prefs.m_Toolchain.empty() ? "Default (CMake decides)" : s.m_Prefs.m_Toolchain.c_str());
        ImGui::TextDisabled("Change it from C++ Project > Toolchain.");

        ImGui::SeparatorText("Keybindings");
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_SizingFixedFit))
        {
            for (std::size_t i = 0; i < kEditorActionCount; ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(EditorActionName(static_cast<EditorAction>(i)));
                ImGui::TableNextColumn();
                auto const& binding = s.m_DraftPrefs.m_Keys[i];
                std::string const label = s.m_RebindAction == static_cast<int>(i) ? std::string("Press a key (Esc cancels)...")
                    : binding.m_Key == SDLK_UNKNOWN ? std::string("Unbound") : FormatKeyBinding(binding);
                if (ImGui::Button((label + "###bind").c_str(), ImVec2(220.0f * s.m_Prefs.m_UiScale, 0.0f))) s.m_RebindAction = static_cast<int>(i);
                ImGui::SameLine();
                if (ImGui::SmallButton("Clear")) s.m_DraftPrefs.m_Keys[i] = KeyBinding{};
                for (std::size_t j = 0; j < kEditorActionCount; ++j)
                {
                    if (j != i && binding.m_Key != SDLK_UNKNOWN && s.m_DraftPrefs.m_Keys[j].m_Key == binding.m_Key
                        && s.m_DraftPrefs.m_Keys[j].m_Mods == binding.m_Mods)
                    {
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "same as %s", EditorActionName(static_cast<EditorAction>(j)));
                        break;
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (ImGui::Button("Default Keybindings")) s.m_DraftPrefs.m_Keys = EditorPrefs{}.m_Keys;

        ImGui::SeparatorText("Layout");
        if (ImGui::Button("Reset Layout"))
        {
            // Applied right away, not on Apply: it's an action, not a setting.
            s.m_Prefs.m_Dock = DockLayout{};
            SetBottomPanelLayout(BottomPanelLayout{});
        }

        ImGui::Separator();
        if (ImGui::Button("Apply"))
        {
            s.m_Prefs.m_UiScale = s.m_DraftPrefs.m_UiScale;
            s.m_Prefs.m_Theme = s.m_DraftPrefs.m_Theme;
            s.m_Prefs.m_AutosaveSeconds = s.m_DraftPrefs.m_AutosaveSeconds;
            s.m_Prefs.m_Keys = s.m_DraftPrefs.m_Keys;
            ApplyEditorStyle(s.m_Prefs);
            SaveEditorPrefsNow(s);
            s.m_RebindAction = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        // Esc cancels a pending rebind first, and leaves a text field or open combo to ImGui
        bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && ImGui::IsWindowFocused()
            && !ImGui::GetIO().WantTextInput;
        if (escaped && s.m_RebindAction >= 0)
        {
            s.m_RebindAction = -1;
            escaped = false;
        }
        if (ImGui::Button("Cancel") || escaped)
        {
            s.m_RebindAction = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("New C++ Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Writes a CMake project into the project's code/ folder.");
        ImGui::InputText("ASGE Folder", s.m_CppAsgeFolderBuf, sizeof(s.m_CppAsgeFolderBuf));
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) s.m_OpenCppAsgeFolderDialog = true;

        bool const canCreate = s.m_CurrentProject && s.m_CppAsgeFolderBuf[0] != '\0';
        if (!canCreate) ImGui::BeginDisabled();
        if (ImGui::Button("Create"))
        {
            auto const result = CreateCppProject(CppInputFor(*s.m_CurrentProject, s.m_Vfs), fs::path(s.m_CppAsgeFolderBuf));
            if (result) LOG_INFO("C++ project created: ", CppProjectDir(s.m_CurrentProject->m_FilePath).string());
            else result.LogError();
            ImGui::CloseCurrentPopup();
        }
        if (!canCreate) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Create a Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (s.m_CurrentProject)
        {
            ImGui::InputTextWithHint(
                "Scene Name", s.m_CreateScenePlaceholder.c_str(), s.m_CreateSceneNameBuf, sizeof(s.m_CreateSceneNameBuf));
            ImGui::SeparatorText("Kind");
            for (auto const kind : { SceneKind::Screen, SceneKind::Overlay, SceneKind::Layer })
            {
                if (ImGui::RadioButton(SceneKindName(kind), s.m_CreateSceneKind == kind)) s.m_CreateSceneKind = kind;
                ImGui::SameLine();
                ImGui::TextDisabled("%s", SceneKindHint(kind));
            }
            if (ImGui::Button("Create"))
            {
                std::string const name =
                    s.m_CreateSceneNameBuf[0] != '\0' ? std::string(s.m_CreateSceneNameBuf) : s.m_CreateScenePlaceholder;
                CreateSceneInProject(*s.m_CurrentProject, name, s.m_SceneManager, s.m_CreateSceneKind);
                SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
                s.m_SelectedEntity = asge::ecs::Entity::Null();
                ResetEntityDisplayIds();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (s.m_OpenCppAsgeFolderDialog)
    {
        SDL_ShowOpenFolderDialog(OnFileDialogResult, &s.m_CppAsgeFolderDialogResult, s.m_Window, nullptr, false);
    }
    if (s.m_OpenCreateProjectFolderDialog)
    {
        SDL_ShowOpenFolderDialog(OnFileDialogResult, &s.m_CreateProjectFolderDialogResult, s.m_Window, nullptr, false);
    }
    if (s.m_OpenSaveProjectAsDialog)
    {
        auto const defaultLocation = s.m_CurrentProject
            ? DialogDefaultLocation(s.m_CurrentProject->m_FilePath.parent_path()) : std::string{};
        SDL_ShowSaveFileDialog(
            OnFileDialogResult, &s.m_SaveProjectAsDialogResult, s.m_Window,
            kProjectFileFilters, 1, defaultLocation.empty() ? nullptr : defaultLocation.c_str());
    }
    if (s.m_OpenOpenProjectDialog)
    {
        SDL_ShowOpenFileDialog(
            OnFileDialogResult, &s.m_OpenProjectDialogResult, s.m_Window, kProjectFileFilters, 1, nullptr, false);
    }
    if (s.m_OpenOpenSceneDialog)
    {
        auto const defaultLocation = s.m_CurrentProject
            ? DialogDefaultLocation(s.m_CurrentProject->m_FilePath.parent_path()) : std::string{};
        SDL_ShowOpenFileDialog(
            OnFileDialogResult, &s.m_OpenSceneDialogResult, s.m_Window,
            kSceneFileFilters, 1, defaultLocation.empty() ? nullptr : defaultLocation.c_str(), false);
    }

    // Recomputed fresh here (not reusing the frame-start hasProject/
    // hasActiveScene above) -- Create a Project's own "Create" button
    // (and Open.../Open Scene's drain blocks) can replace currentProject
    // entirely earlier in this same frame, and the frame-start flags
    // would then be stale (computed against the OLD project) for
    // everything drawn after that point, the scene modals included. Reusing a
    // stale one here once indexed m_Scenes with a leftover valid-
    // looking index into a NEW, still-empty project -- a real vector-
    // subscript-out-of-range crash this same fix already went in for
    // the Project/Scene HUD below; shared by both, and by every panel
    // drawn after this point that gates a button on project/scene
    // existence (Create Entity, Load Asset..., Add mount).
    bool const freshHasProject = s.m_CurrentProject.has_value();
    bool const freshHasActiveScene = s.m_CurrentProject
        && s.m_CurrentProject->m_ActiveSceneIndex >= 0
        && s.m_CurrentProject->m_ActiveSceneIndex < static_cast<int>( s.m_CurrentProject->m_Scenes.size() );

    // View > Scene's Rename and Delete modals. Opened from flags set in the
    // menu: an InputText inside a menu loses its commit when the menu
    // closes, and a popup opened from inside one closes with it.
    if ( ImGui::BeginPopupModal( "Rename Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
    {
        if ( !freshHasActiveScene )
        {
            ImGui::CloseCurrentPopup();
        }
        else
        {
            auto& active = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
            if ( ImGui::IsWindowAppearing() ) ImGui::SetKeyboardFocusHere();
            bool const submitted = ImGui::InputText(
                "Scene Name", s.m_SceneNameBuf, sizeof( s.m_SceneNameBuf ), ImGuiInputTextFlags_EnterReturnsTrue );
            if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if ( ImGui::Button( "Rename" ) || submitted )
            {
                std::string const newName = s.m_SceneNameBuf[0] != '\0' ? std::string( s.m_SceneNameBuf ) : active.m_Name;
                bool const nameTaken = std::any_of(
                    s.m_CurrentProject->m_Scenes.begin(), s.m_CurrentProject->m_Scenes.end(),
                    [&]( ProjectScene const& inScene ) { return &inScene != &active && inScene.m_Name == newName; } );

                if ( newName == active.m_Name )
                {
                    ImGui::CloseCurrentPopup(); // nothing to rename
                }
                else if ( nameTaken )
                {
                    LOG_ERROR( "\"", newName, "\" is already a scene in this project -- not renamed" ); // stays open to pick another
                }
                else
                {
                    fs::path const newPath = active.m_Path.parent_path() / ( newName + ".asgescene" );
                    std::error_code ec;
                    fs::rename( active.m_Path, newPath, ec ); // an actual move, not FileIO::Copy -- no leftover old file
                    if ( ec )
                    {
                        LOG_ERROR( "Failed to rename scene file to \"", newPath.string(), "\": ", ec.message() );
                    }
                    else
                    {
                        std::error_code groupsEc;
                        fs::rename( GroupsFilePath( active.m_Path ), GroupsFilePath( newPath ), groupsEc ); // none yet is fine
                        for ( auto& screen : s.m_CurrentProject->m_Scenes ) // screens that show it keep showing it
                        {
                            std::replace( screen.m_Layers.begin(), screen.m_Layers.end(), active.m_Name, newName );
                        }
                        active.m_Name = newName;
                        active.m_Path = newPath;
                        RenameActiveSceneWithGroups( s.m_SceneManager, newPath.string() ); // keep SceneManager's own identity in sync
                        LOG_INFO( "Scene renamed to ", newPath.string() );
                        ImGui::CloseCurrentPopup();
                    }
                }
            }
        }
        ImGui::EndPopup();
    }

    if ( ImGui::BeginPopupModal( "Delete Scene?", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
    {
        if ( !freshHasActiveScene )
        {
            ImGui::CloseCurrentPopup();
        }
        else
        {
            auto& activeScene = s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex];
            ImGui::Text( "Delete \"%s\"?", activeScene.m_Name.c_str() );
            ImGui::TextUnformatted( "Its .asgescene file (and entity groups) are removed from disk. This cannot be undone." );
            if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if ( ImGui::Button( "Delete" ) )
            {
                fs::path const deletedPath = activeScene.m_Path;
                std::error_code removeEc;
                fs::remove( deletedPath, removeEc );
                if ( removeEc )
                {
                    // Keep the scene in the project rather than list a file we failed to remove.
                    LOG_ERROR( "Failed to delete scene file \"", deletedPath.string(), "\": ", removeEc.message() );
                }
                else
                {
                    fs::remove( GroupsFilePath( deletedPath ), removeEc ); // none yet is fine

                    // The active scene is live in the Registry, not snapshotted, so UnloadScene is all it takes.
                    s.m_SceneManager.UnloadScene();
                    GroupsFor( deletedPath.string() ).clear();
                    int const deletedIndex = s.m_CurrentProject->m_ActiveSceneIndex;
                    for ( auto& screen : s.m_CurrentProject->m_Scenes ) // a deleted layer is no screen's layer any more
                    {
                        std::erase( screen.m_Layers, s.m_CurrentProject->m_Scenes[deletedIndex].m_Name );
                    }
                    s.m_CurrentProject->m_Scenes.erase( s.m_CurrentProject->m_Scenes.begin() + deletedIndex );
                    s.m_CurrentProject->m_ActiveSceneIndex = -1; // SwitchToScene must not try to save the deleted scene
                    s.m_SelectedEntity = asge::ecs::Entity::Null();
                    ResetEntityDisplayIds();

                    if ( !s.m_CurrentProject->m_Scenes.empty() )
                    {
                        int const next = std::min( deletedIndex, static_cast<int>( s.m_CurrentProject->m_Scenes.size() ) - 1 );
                        SwitchToScene(
                            *s.m_CurrentProject, next, s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SelectedEntity );
                    }

                    auto const saveResult = SaveProject(
                        s.m_Vfs, s.m_SceneManager.GetRegistry(), *s.m_CurrentProject, s.m_GridSpacing, s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps );
                    if ( !saveResult ) saveResult.LogError();
                    SyncCppProject( *s.m_CurrentProject, s.m_Vfs );
                    LOG_INFO( "Scene deleted: ", deletedPath.string() );
                }
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    // Four fixed HUDs, not regular panels -- no title bar/move/
    // collapse/close, repositioned every frame (ImGuiCond_Always, not
    // FirstUseEver) so none can be dragged away, hidden behind another
    // window, or lost the way a field inside a closable/collapsible
    // panel could be. Each is placed flush against the
    // previous one's own right edge (GetWindowPos/GetWindowSize read
    // right before each End()), and the whole row is anchored off
    // hudGroupWidth so the group as a whole sits centered over the
    // scene viewport (between the docked panels) rather than the first panel alone.
    float const hudGroupStartX = s.m_Prefs.m_Dock.m_LeftWidth
        + ( ImGui::GetIO().DisplaySize.x - s.m_Prefs.m_Dock.m_LeftWidth - s.m_Prefs.m_Dock.m_RightWidth ) * 0.5f
        - s.m_HudGroupWidth * 0.5f;
    constexpr float kHudGap = 8.0f;

    // Project/Scene HUD -- prepended ahead of the mouse-position HUD.
    // Needs real input (the Scene combo), so unlike the two pure-
    // display HUDs after it, no NoInputs.

    ImVec2 projectHudPos, projectHudSize;
    {
        ImGuiWindowFlags const kProjectHudFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
          | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
          | ImGuiWindowFlags_NoMove;

        ImGui::SetNextWindowPos( ImVec2( hudGroupStartX, ImGui::GetFrameHeight() + 4.0f ), ImGuiCond_Always );
        ImGui::SetNextWindowBgAlpha( 0.55f );
        ImGui::Begin( "##ProjectHud", nullptr, kProjectHudFlags );

        if ( !s.m_CurrentProject )
        {
            ImGui::TextUnformatted( "Project: (none)" );
        }
        else
        {
            ImGui::Text( "Project: %s", s.m_CurrentProject->m_FilePath.stem().string().c_str() );
            ImGui::SameLine();

            std::string const currentSceneName = freshHasActiveScene
                ? s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex].m_Name : std::string( "(none)" );
            ImGui::SetNextItemWidth( 150.0f );
            if ( ImGui::BeginCombo( "Scene", currentSceneName.c_str() ) )
            {
                for ( std::size_t i = 0; i < s.m_CurrentProject->m_Scenes.size(); ++i )
                {
                    bool const isSelected = static_cast<int>( i ) == s.m_CurrentProject->m_ActiveSceneIndex;
                    if ( ImGui::Selectable( s.m_CurrentProject->m_Scenes[i].m_Name.c_str(), isSelected ) && !isSelected )
                    {
                        SwitchToScene(
                            *s.m_CurrentProject, static_cast<int>( i ),
                            s.m_SceneManager, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SelectedEntity );
                    }
                }
                ImGui::EndCombo();
            }

            // A white-filled dot, shown only while the active scene has
            // unsaved edits.
            if ( freshHasActiveScene && s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex].m_Dirty )
            {
                ImGui::SameLine();
                float const radius = 5.0f;
                ImVec2 const cursor = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddCircleFilled(
                    ImVec2( cursor.x + radius, cursor.y + ImGui::GetTextLineHeight() * 0.5f ),
                    radius, IM_COL32( 255, 255, 255, 255 ) );
                ImGui::Dummy( ImVec2( radius * 2.0f + 4.0f, ImGui::GetTextLineHeight() ) );
            }
        }

        projectHudPos = ImGui::GetWindowPos();
        projectHudSize = ImGui::GetWindowSize();
        ImGui::End();
    }

    ImVec2 mouseHudPos, mouseHudSize;
    {
        ImGuiWindowFlags const kMouseHudFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
          | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
          | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

        ImGui::SetNextWindowPos(
            ImVec2( projectHudPos.x + projectHudSize.x + kHudGap, projectHudPos.y ), ImGuiCond_Always );
        ImGui::SetNextWindowBgAlpha( 0.55f );
        ImGui::Begin( "##MouseHud", nullptr, kMouseHudFlags );

        // Screen (window-relative pixels, what mouse events report) and
        // world (via the same ScreenToWorld the viewport picking/gizmo
        // code already uses) -- both, since which one's useful depends
        // on whether you're placing something by eye or matching a
        // Transform's own numbers in the Inspector.
        ImVec2 const mouseScreen = ImGui::GetIO().MousePos;
        auto const mouseWorld = asge::video::ScreenToWorld(
            s.m_VideoSys.GetRenderer().GetCamera(), s.m_VideoSys.GetRenderer().GetViewport(),
            asge::math::Float2{ mouseScreen.x, mouseScreen.y } );
        ImGui::Text( "Mouse: screen (%.0f, %.0f)  world (%.1f, %.1f)",
            mouseScreen.x, mouseScreen.y, mouseWorld.x(), mouseWorld.y() );

        mouseHudPos = ImGui::GetWindowPos();
        mouseHudSize = ImGui::GetWindowSize();
        ImGui::End();
    }
    ImVec2 viewHudPos, viewHudSize;
    {
        ImGuiWindowFlags const kViewHudFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
          | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
          | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

        ImGui::SetNextWindowPos(
            ImVec2( mouseHudPos.x + mouseHudSize.x + kHudGap, mouseHudPos.y ), ImGuiCond_Always );
        ImGui::SetNextWindowBgAlpha( 0.55f );
        ImGui::Begin( "##ViewSettingsHud", nullptr, kViewHudFlags );

        ImGui::Text( "Grid: %.0f", s.m_GridSpacing );
        ImGui::SameLine();
        ImGui::Text( "Game Window: %dx%d @ %d FPS", s.m_TargetGameWidth, s.m_TargetGameHeight, s.m_TargetGameFps );

        viewHudPos = ImGui::GetWindowPos();
        viewHudSize = ImGui::GetWindowSize();
        ImGui::End();
    }
    {
        // Its own panel rather than living inside ##ViewSettingsHud --
        // a real button, so (unlike the pure-display HUDs either side
        // of it) this one can't be NoInputs.
        ImGuiWindowFlags const kRestoreViewFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
          | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
          | ImGuiWindowFlags_NoMove;

        ImGui::SetNextWindowPos(
            ImVec2( viewHudPos.x + viewHudSize.x + kHudGap, viewHudPos.y ), ImGuiCond_Always );
        ImGui::SetNextWindowBgAlpha( 0.55f );
        // NoDecoration drops the title bar/resize grip/scrollbar but not
        // ImGui's own window border, which is a separate style var --
        // pushed to 0 here (just this one window) since it'd otherwise
        // outline the button in a thin rect that reads as a second,
        // redundant border around it.
        ImGui::PushStyleVar( ImGuiStyleVar_WindowBorderSize, 0.0f );
        ImGui::Begin( "##RestoreViewHud", nullptr, kRestoreViewFlags );

        // Reset pan/zoom back to Camera's own defaults (origin, 1x) --
        // the one way back to a known view once middle-drag/scroll has
        // wandered off, short of eyeballing values back by hand.
        if (ImGui::Button("Restore View")) s.m_VideoSys.GetRenderer().SetCamera(asge::video::Camera{});

        ImVec2 const restoreViewPos = ImGui::GetWindowPos();
        ImVec2 const restoreViewSize = ImGui::GetWindowSize();
        ImGui::End();
        ImGui::PopStyleVar();

        // Feeds next frame's hudGroupStartX -- see its own comment above.
        s.m_HudGroupWidth = ( restoreViewPos.x + restoreViewSize.x ) - hudGroupStartX;
    }

    // Phase 3: entity list panel drives the same selection state as
    // viewport picking (Phase 2) -- one selection state, two input paths.
    auto entityListResult = DrawEntityListPanel(
        s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, freshHasProject,
        GroupsFor(s.m_SceneManager.CurrentScenePath().value_or(std::string{})), s.m_Prefs.m_Dock,
        s.m_KeyAction == EditorAction::CreateGroup, s.m_KeyAction == EditorAction::CollapseAll,
        CollectAdditiveEntities(s.m_SceneManager, s.m_CurrentProject ? &*s.m_CurrentProject : nullptr));
    // Entity shortcuts become the same result the panel's buttons and context menu report.
    bool const hasSelection = s.m_SelectedEntity != asge::ecs::Entity::Null();
    auto const keyHierarchyAction = [&]( HierarchyAction inAction )
    {
        if (!hasSelection || entityListResult.m_Action != HierarchyAction::None) return;
        entityListResult.m_Action = inAction;
        entityListResult.m_Target = s.m_SelectedEntity;
    };
    switch (s.m_KeyAction.value_or(EditorAction::Count))
    {
        case EditorAction::CreateEntity:    entityListResult.m_CreateClicked |= freshHasProject; break;
        case EditorAction::CreateUIElement: entityListResult.m_CreateUIElementClicked |= freshHasProject; break;
        case EditorAction::CreatePath:      entityListResult.m_CreatePathClicked |= freshHasProject; break;
        case EditorAction::NewChild:        keyHierarchyAction(HierarchyAction::NewChild); break;
        case EditorAction::DeleteEntity:    keyHierarchyAction(HierarchyAction::Remove); break;
        case EditorAction::DetachEntity:    keyHierarchyAction(HierarchyAction::Detach); break;
        default: break;
    }
    if (entityListResult.m_GroupsChanged) MarkActiveSceneDirty(s.m_CurrentProject);
    if (entityListResult.m_CreateClicked)
    {
        // Phase 5: "Create entity" goes through the same Registry::
        // CreateEntity() + AddComponent() gameplay code uses -- no
        // separate editor-only construction API. A bare Transform is
        // the minimum needed for the new entity to be visible/pickable
        // here; SceneId tags it into the active scene so Save doesn't
        // silently drop it (see DuplicateEntity's own comment).
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
    }

    if (entityListResult.m_CreatePathClicked)
    {
        // A route entity: a Transform plus a Path whose waypoint 0 sits
        // on the entity's own origin, with a second point so the spline
        // exists straight away. Followers are dragged under it later.
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            auto& registry = s.m_SceneManager.GetRegistry();
            registry.AddComponent<Transform>(created.Value(), Transform{});
            registry.AddComponent<asge::game::components::Name>(created.Value(), asge::game::components::Name{"Path"});
            Path path;
            path.m_Waypoints = { asge::math::Float2{0.0f, 0.0f}, asge::math::Float2{100.0f, 0.0f} };
            RebuildPath(path);
            registry.AddComponent<Path>(created.Value(), path);
            if (auto const& scenePath = s.m_SceneManager.CurrentScenePath())
            {
                registry.AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*scenePath});
            }
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
    }

    // Phase 16: Create UI Element -- Type Selection -> Creation, with a
    // Back button on the latter returning to the former. Every OpenPopup
    // call below sits at this same top-level ID-stack depth (never
    // issued from inside another popup's own Begin/EndPopupModal block)
    // -- see the Grid/Game Window modals' own comment above for what
    // silently breaks otherwise; a Back/Cancel-triggered reopen is
    // consumed on the following frame instead; same one-frame lag as
    // hudGroupWidth above, imperceptible here too.
    auto const resetUICreateDraft = [&](UIElementType inType) noexcept
    {
        s.m_UICreate.m_Type = inType;
        s.m_UICreate.m_NameBuf[0] = '\0';
        s.m_UICreate.m_Pos[0] = s.m_UICreate.m_Pos[1] = 0.0f;
        s.m_UICreate.m_Size[0] = DefaultUISize(inType).x();
        s.m_UICreate.m_Size[1] = DefaultUISize(inType).y();
        s.m_UICreate.m_AutoSize = true;
        s.m_UICreate.m_ScreenSpace = true;
        s.m_UICreate.m_Enabled = true;
        s.m_UICreate.m_TextBuf[0] = '\0';
        s.m_UICreate.m_FontPath.clear();
        s.m_UICreate.m_FontPixelHeight = asge::game::ui::consts::kFontPixelHeight;
        s.m_UICreate.m_Align = static_cast<int>(asge::str::TextAlign::Left);
        s.m_UICreate.m_VAlign = static_cast<int>(asge::game::components::VerticalAlign::Center);
        FloatFromColor(asge::game::ui::consts::kDefaultColor, s.m_UICreate.m_TextColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_Color, s.m_UICreate.m_ButtonColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_HoverColor, s.m_UICreate.m_ButtonHoverColor);
        FloatFromColor(asge::game::ui::consts::kStateColor.m_PressedColor, s.m_UICreate.m_ButtonPressedColor);

        s.m_UICreate.m_Checked = false;
        FloatFromColor(asge::game::ui::consts::kDefaultColor, s.m_UICreate.m_CheckColor);
        s.m_UICreate.m_Min = 0.0f; s.m_UICreate.m_Max = 1.0f; s.m_UICreate.m_Value = 0.0f;
        FloatFromColor(asge::graphics::colors::s_Gray, s.m_UICreate.m_TrackColor);
        s.m_UICreate.m_FillDirection = 0;
        s.m_UICreate.m_BarMin = 0.0f; s.m_UICreate.m_BarMax = 1.0f; s.m_UICreate.m_BarStart = 0.0f; s.m_UICreate.m_BarStep = 0.1f;
        FloatFromColor(asge::graphics::colors::s_DarkGray, s.m_UICreate.m_BarBackground);
        FloatFromColor(asge::graphics::colors::s_Magenta, s.m_UICreate.m_BarFill);
        FloatFromColor(asge::graphics::colors::s_LightGray, s.m_UICreate.m_BarBorder);
        FloatFromColor(asge::graphics::colors::s_ShadowBlack, s.m_UICreate.m_Background);
        s.m_UICreate.m_Border = true;
        FloatFromColor(asge::graphics::colors::s_LightGray, s.m_UICreate.m_BorderColor);
        s.m_UICreate.m_Margin[0] = s.m_UICreate.m_Margin[1] = 0.0f;
        s.m_UICreate.m_Padding[0] = s.m_UICreate.m_Padding[1] = 0.0f;
        s.m_UICreate.m_Spacing[0] = s.m_UICreate.m_Spacing[1] = 0.0f;
        s.m_UICreate.m_Layout = static_cast<int>(asge::game::components::PanelLayout::Absolute);
        s.m_UICreate.m_LayoutRows = s.m_UICreate.m_LayoutCols = 3;
        s.m_UICreate.m_Parent = asge::ecs::Entity::Null();
    };

    bool wantOpenUICreate = false;
    if (entityListResult.m_CreateUIElementClicked) ImGui::OpenPopup("Select UI Element Type");

    // AlwaysAutoResize sizes to the content, not the title bar, which would clip it
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::CalcTextSize("Select UI Element Type").x
        + ImGui::GetStyle().WindowPadding.x * 2.0f + ImGui::GetFrameHeight(), 0.0f), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::BeginPopupModal("Select UI Element Type", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (ImGui::Selectable("Button"))
        {
            resetUICreateDraft(UIElementType::Button);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Label"))
        {
            resetUICreateDraft(UIElementType::Label);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Checkbox"))
        {
            resetUICreateDraft(UIElementType::Checkbox);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Slider"))
        {
            resetUICreateDraft(UIElementType::Slider);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Progress Bar"))
        {
            resetUICreateDraft(UIElementType::ProgressBar);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Panel"))
        {
            resetUICreateDraft(UIElementType::Panel);
            wantOpenUICreate = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (wantOpenUICreate) ImGui::OpenPopup("Create UI Element");

    bool wantOpenUIType = false;
    if (ImGui::BeginPopupModal("Create UI Element", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        bool const isButton = s.m_UICreate.m_Type == UIElementType::Button;
        bool const isLabel = s.m_UICreate.m_Type == UIElementType::Label;
        bool const isCheckbox = s.m_UICreate.m_Type == UIElementType::Checkbox;
        bool const isSlider = s.m_UICreate.m_Type == UIElementType::Slider;
        bool const isPanel = s.m_UICreate.m_Type == UIElementType::Panel;
        bool const isProgressBar = s.m_UICreate.m_Type == UIElementType::ProgressBar;
        static char const* const kTypeNames[]{ "Button", "Label", "Checkbox", "Slider", "Panel", "Progress Bar" };
        ImGui::Text("Type: %s", kTypeNames[static_cast<int>(s.m_UICreate.m_Type)]);
        ImGui::InputTextWithHint("Name", "(unnamed)", s.m_UICreate.m_NameBuf, sizeof(s.m_UICreate.m_NameBuf));
        ImGui::DragFloat2("Position", s.m_UICreate.m_Pos);
        ImGui::Checkbox("Screen Space", &s.m_UICreate.m_ScreenSpace);

        if (isLabel)
        {
            ImGui::Checkbox("Auto Size", &s.m_UICreate.m_AutoSize);
            if (!s.m_UICreate.m_AutoSize) ImGui::DragFloat2("Size", s.m_UICreate.m_Size, 1.0f, 1.0f, 4096.0f);
        }
        else
        {
            ImGui::DragFloat2("Size", s.m_UICreate.m_Size, 1.0f, 1.0f, 4096.0f);
        }

        if (isButton || isCheckbox || isSlider)
        {
            ImGui::Checkbox("Enabled", &s.m_UICreate.m_Enabled);
            // Button state colors / Checkbox box colors / Slider thumb colors
            ImGui::ColorEdit4(isSlider ? "Thumb Color" : "Color", s.m_UICreate.m_ButtonColor);
            ImGui::ColorEdit4(isSlider ? "Thumb Hover Color" : "Hover Color", s.m_UICreate.m_ButtonHoverColor);
            ImGui::ColorEdit4(isSlider ? "Thumb Pressed Color" : "Pressed Color", s.m_UICreate.m_ButtonPressedColor);
        }

        if (isCheckbox)
        {
            ImGui::Checkbox("Checked", &s.m_UICreate.m_Checked);
            ImGui::ColorEdit4("Check Color", s.m_UICreate.m_CheckColor);
        }

        if (isSlider)
        {
            ImGui::DragFloat("Min", &s.m_UICreate.m_Min, 0.05f);
            ImGui::DragFloat("Max", &s.m_UICreate.m_Max, 0.05f);
            ImGui::SliderFloat("Value", &s.m_UICreate.m_Value, s.m_UICreate.m_Min, s.m_UICreate.m_Max);
            ImGui::ColorEdit4("Track Color", s.m_UICreate.m_TrackColor);
        }

        if (isProgressBar)
        {
            static char const* const kDirectionNames[]{ "Left to Right", "Right to Left", "Top to Bottom", "Bottom to Top" };
            ImGui::Combo("Fill Direction", &s.m_UICreate.m_FillDirection, kDirectionNames, 4);
            ImGui::DragFloat("Min", &s.m_UICreate.m_BarMin, 0.05f);
            ImGui::DragFloat("Max", &s.m_UICreate.m_BarMax, 0.05f);
            ImGui::SliderFloat("Start", &s.m_UICreate.m_BarStart, s.m_UICreate.m_BarMin, s.m_UICreate.m_BarMax);
            ImGui::DragFloat("Default Step", &s.m_UICreate.m_BarStep, 0.01f);
            ImGui::ColorEdit4("Background", s.m_UICreate.m_BarBackground);
            ImGui::ColorEdit4("Fill", s.m_UICreate.m_BarFill);
            ImGui::ColorEdit4("Border", s.m_UICreate.m_BarBorder);
        }

        if (isPanel)
        {
            ImGui::ColorEdit4("Background", s.m_UICreate.m_Background);
            ImGui::Checkbox("Border", &s.m_UICreate.m_Border);
            if (s.m_UICreate.m_Border) ImGui::ColorEdit4("Border Color", s.m_UICreate.m_BorderColor);
            ImGui::DragFloat2("Margin", s.m_UICreate.m_Margin, 0.5f, 0.0f, 4096.0f);
            ImGui::DragFloat2("Padding", s.m_UICreate.m_Padding, 0.5f, 0.0f, 4096.0f);
            ImGui::DragFloat2("Spacing", s.m_UICreate.m_Spacing, 0.5f, 0.0f, 4096.0f);
            static char const* const kLayoutNames[]{ "Absolute", "Grid", "VStack", "HStack" };
            ImGui::Combo("Layout", &s.m_UICreate.m_Layout, kLayoutNames, 4);
            auto const layout = static_cast<asge::game::components::PanelLayout>(s.m_UICreate.m_Layout);
            if (layout == asge::game::components::PanelLayout::Grid)
            {
                ImGui::DragInt("Rows", &s.m_UICreate.m_LayoutRows, 0.1f, 1, 64);
                ImGui::DragInt("Columns", &s.m_UICreate.m_LayoutCols, 0.1f, 1, 64);
            }
            else if (layout == asge::game::components::PanelLayout::VStack)
            {
                ImGui::DragInt("Rows", &s.m_UICreate.m_LayoutRows, 0.1f, 1, 64);
            }
            else if (layout == asge::game::components::PanelLayout::HStack)
            {
                ImGui::DragInt("Columns", &s.m_UICreate.m_LayoutCols, 0.1f, 1, 64);
            }
        }

        // Phase 17: Panel Parent -- any widget (a Panel included, for
        // nesting) can be created as a child of an existing panel, which
        // then lays it out (systems::UILayoutSystem).
        ImGui::Separator();
        ImGui::TextUnformatted("Panel Parent");
        {
            std::vector<asge::ecs::Entity> panels;
            for (auto [entity, panel] : s.m_SceneManager.GetRegistry().View<asge::game::components::UIPanel>())
            {
                (void)panel;
                panels.push_back(entity);
            }
            std::sort(panels.begin(), panels.end(), [&](asge::ecs::Entity inA, asge::ecs::Entity inB)
            {
                return GetEntityLabel(s.m_SceneManager.GetRegistry(), inA) < GetEntityLabel(s.m_SceneManager.GetRegistry(), inB);
            });

            std::string const currentLabel = s.m_UICreate.m_Parent == asge::ecs::Entity::Null()
                ? std::string("(none)") : GetEntityLabel(s.m_SceneManager.GetRegistry(), s.m_UICreate.m_Parent);
            if (ImGui::BeginCombo("Parent", currentLabel.c_str()))
            {
                if (ImGui::Selectable("(none)", s.m_UICreate.m_Parent == asge::ecs::Entity::Null()))
                {
                    s.m_UICreate.m_Parent = asge::ecs::Entity::Null();
                }
                for (auto panelEntity : panels)
                {
                    ImGui::PushID(static_cast<int>(panelEntity.m_Index));
                    if (ImGui::Selectable(GetEntityLabel(s.m_SceneManager.GetRegistry(), panelEntity).c_str(),
                                          s.m_UICreate.m_Parent == panelEntity))
                    {
                        s.m_UICreate.m_Parent = panelEntity;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            if (panels.empty()) ImGui::TextDisabled("No panels in the scene yet.");
        }

        if (isButton || isLabel)
        {
            ImGui::Separator();
            ImGui::TextUnformatted(isButton ? "Button Text (optional)" : "Text");
            ImGui::InputText("Content", s.m_UICreate.m_TextBuf, sizeof(s.m_UICreate.m_TextBuf));
            // Font is a loadable asset like Texture/Audio/Animation (Phase
            // 16) -- picked from what's known to be loaded, same
            // DrawAssetPathCombo widget Sprite/AudioSource/Animation's own
            // dropdowns use, not a hand-typed path.
            DrawAssetPathCombo("Font Path", s.m_UICreate.m_FontPath, KnownFontPaths(s.m_SceneManager.GetRegistry()));
            ImGui::DragInt("Font Size", &s.m_UICreate.m_FontPixelHeight, 1.0f, 1, 256);
            if (ImGui::IsItemHovered())
            {
                auto const atlasSize = asge::media::Font::GetAtlasSize();
                ImGui::SetTooltip(
                    "Every font bakes into a fixed %dx%d atlas -- too large a size for a "
                    "given font's own glyphs to all fit fails to resolve.", atlasSize.x(), atlasSize.y());
            }
            static char const* const kAlignNames[]{ "None", "Left", "Center", "Right" };
            ImGui::Combo("Align", &s.m_UICreate.m_Align, kAlignNames, 4);
            static char const* const kVAlignNames[]{ "Top", "Center", "Bottom" };
            ImGui::Combo("Vertical Align", &s.m_UICreate.m_VAlign, kVAlignNames, 3);
            ImGui::ColorEdit4("Text Color", s.m_UICreate.m_TextColor);
        }

        ImGui::Separator();
        if (ImGui::Button("Back"))
        {
            wantOpenUIType = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("Create"))
        {
            asge::game::ui::TextDesc text;
            text.m_Content = s.m_UICreate.m_TextBuf;
            text.m_FontPath = s.m_UICreate.m_FontPath;
            text.m_FontPixelHeight = s.m_UICreate.m_FontPixelHeight;
            text.m_Align = static_cast<asge::str::TextAlign>(s.m_UICreate.m_Align);
            text.m_VerticalAlign = static_cast<asge::game::components::VerticalAlign>(s.m_UICreate.m_VAlign);
            text.m_Color = ColorFromFloat4(s.m_UICreate.m_TextColor);

            // Phase 16: MUST go through UI.hpp's own Create*, not a
            // hand-rolled AddComponent sequence -- these are the exact
            // functions gameplay code uses to spawn a Button/Label.
            auto& registry = s.m_SceneManager.GetRegistry();
            asge::math::Float2 const position{ s.m_UICreate.m_Pos[0], s.m_UICreate.m_Pos[1] };
            asge::math::Float2 const size{ s.m_UICreate.m_Size[0], s.m_UICreate.m_Size[1] };
            asge::game::components::details::StateColors const stateColors{
                ColorFromFloat4(s.m_UICreate.m_ButtonColor), ColorFromFloat4(s.m_UICreate.m_ButtonHoverColor),
                ColorFromFloat4(s.m_UICreate.m_ButtonPressedColor) };

            asge::Result<asge::ecs::Entity> created = [&]
            {
                using namespace asge::game::ui;
                switch (s.m_UICreate.m_Type)
                {
                case UIElementType::Button:
                    return CreateButton(registry, ButtonDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_Colors = stateColors, .m_ScreenSpace = s.m_UICreate.m_ScreenSpace,
                        .m_Text = text });
                case UIElementType::Label:
                    return CreateLabel(registry, LabelDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position,
                        .m_Size = s.m_UICreate.m_AutoSize ? std::nullopt : std::optional<asge::math::Float2>(size),
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace, .m_Text = text });
                case UIElementType::Checkbox:
                    return CreateCheckbox(registry, CheckboxDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_BoxColors = stateColors,
                        .m_CheckColor = ColorFromFloat4(s.m_UICreate.m_CheckColor), .m_Checked = s.m_UICreate.m_Checked,
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::Slider:
                    return CreateSlider(registry, SliderDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Enabled = s.m_UICreate.m_Enabled, .m_Position = position,
                        .m_Size = size, .m_Min = s.m_UICreate.m_Min, .m_Max = s.m_UICreate.m_Max, .m_Value = s.m_UICreate.m_Value,
                        .m_TrackColor = ColorFromFloat4(s.m_UICreate.m_TrackColor), .m_ThumbColor = stateColors,
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::ProgressBar:
                    return CreateProgressBar(registry, ProgressBarDesc{
                        .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position, .m_Size = size,
                        .m_Direction = static_cast<asge::game::components::FillDirection>(s.m_UICreate.m_FillDirection),
                        .m_Min = s.m_UICreate.m_BarMin, .m_Max = s.m_UICreate.m_BarMax, .m_Start = s.m_UICreate.m_BarStart,
                        .m_DefaultStep = s.m_UICreate.m_BarStep,
                        .m_BackgroundColor = ColorFromFloat4(s.m_UICreate.m_BarBackground),
                        .m_FillColor = ColorFromFloat4(s.m_UICreate.m_BarFill),
                        .m_BorderColor = ColorFromFloat4(s.m_UICreate.m_BarBorder),
                        .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
                case UIElementType::Panel:
                    break;
                }

                using namespace asge::game::components;
                LayoutSpec layout = LayoutAbsolute{};
                switch (static_cast<PanelLayout>(s.m_UICreate.m_Layout))
                {
                case PanelLayout::Absolute: break;
                case PanelLayout::Grid: layout = LayoutGrid{ .m_Rows = s.m_UICreate.m_LayoutRows, .m_Cols = s.m_UICreate.m_LayoutCols }; break;
                case PanelLayout::VStack: layout = LayoutVStack{ .m_Rows = s.m_UICreate.m_LayoutRows }; break;
                case PanelLayout::HStack: layout = LayoutHStack{ .m_Cols = s.m_UICreate.m_LayoutCols }; break;
                }
                return CreatePanel(registry, PanelDesc{
                    .m_Name = s.m_UICreate.m_NameBuf, .m_Position = position, .m_Size = size,
                    .m_Background = ColorFromFloat4(s.m_UICreate.m_Background), .m_Layout = layout,
                    .m_Padding = { s.m_UICreate.m_Padding[0], s.m_UICreate.m_Padding[1] },
                    .m_Margin = { s.m_UICreate.m_Margin[0], s.m_UICreate.m_Margin[1] },
                    .m_Spacing = { s.m_UICreate.m_Spacing[0], s.m_UICreate.m_Spacing[1] },
                    .m_Border = s.m_UICreate.m_Border, .m_BorderColor = ColorFromFloat4(s.m_UICreate.m_BorderColor),
                    .m_ScreenSpace = s.m_UICreate.m_ScreenSpace });
            }();

            if (created)
            {
                // Phase 17: Panel Parent -- the chosen panel lays the new
                // widget out from the next frame on (UILayoutSystem).
                if (s.m_UICreate.m_Parent != asge::ecs::Entity::Null())
                {
                    AttachChild(registry, s.m_UICreate.m_Parent, created.Value());
                }

                if (auto const& path = s.m_SceneManager.CurrentScenePath())
                {
                    s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*path});
                }
                s.m_SelectedEntity = created.Value();
                // A freshly-created UILabel/RenderInfo has nothing
                // resolved yet (m_Font/m_Texture stay null) until this
                // runs -- same reasoning as
                // AssetContextAction::CreateEntity/AttachTo above.
                s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
                MarkActiveSceneDirty(s.m_CurrentProject);
                ImGui::CloseCurrentPopup();
            }
            else created.LogError(); // e.g. text content with no font path -- left open so it can be fixed
        }
        ImGui::EndPopup();
    }
    if (wantOpenUIType) ImGui::OpenPopup("Select UI Element Type");

    // Phase 13: New Child/Detach/Remove (the Entities tree's row context
    // menu) and Reparent (a row dropped onto another) -- same "goes
    // through the same Registry/Hierarchy calls gameplay code uses" as
    // Create Entity above.
    switch (entityListResult.m_Action)
    {
    case HierarchyAction::NewChild:
    {
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            AttachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_Target, created.Value());
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
        break;
    }
    case HierarchyAction::Detach:
        DetachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case HierarchyAction::Remove:
    {
        DestroyEntityGraph(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        // Remove can take out a whole subtree at once -- selectedEntity
        // might have been one of its descendants, not just the
        // right-clicked entity itself, so re-check aliveness rather than
        // only comparing against m_Target (same check DuplicateEntity
        // already does for the same reason).
        auto const alive = s.m_SceneManager.GetRegistry().AllEntities();
        if (std::find(alive.begin(), alive.end(), s.m_SelectedEntity) == alive.end())
        {
            s.m_SelectedEntity = asge::ecs::Entity::Null();
        }
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    }
    case HierarchyAction::Reparent:
        AttachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_NewParent, entityListResult.m_Target);
        SnapFollowerToPathStart(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case HierarchyAction::None:
        break;
    }

    auto inspectorResult = DrawInspectorPanel(
        s.m_SceneManager.GetRegistry(), s.m_SelectedEntity,
        KnownTexturePaths(s.m_SceneManager.GetRegistry()),
        KnownAudioPaths(s.m_SceneManager.GetRegistry()),
        KnownFontPaths(s.m_SceneManager.GetRegistry()),
        s.m_WaypointEdit, s.m_ColliderDraw, &s.m_Prefs.m_Dock);

    if (inspectorResult.m_FieldChanged) MarkActiveSceneDirty(s.m_CurrentProject);
    if (inspectorResult.m_Action == EntityAction::None && s.m_SelectedEntity != asge::ecs::Entity::Null())
    {
        if (s.m_KeyAction == EditorAction::DuplicateEntity) inspectorResult.m_Action = EntityAction::Duplicate;
        else if (s.m_KeyAction == EditorAction::SaveAsPrefab) inspectorResult.m_Action = EntityAction::SaveAsPrefab;
    }

    switch (inspectorResult.m_Action)
    {
    case EntityAction::Delete:
        if (auto const destroyResult = s.m_SceneManager.GetRegistry().DestroyEntity(s.m_SelectedEntity); !destroyResult)
        {
            destroyResult.LogError();
        }
        s.m_SelectedEntity = asge::ecs::Entity::Null();
        break;
    case EntityAction::Duplicate:
        if (auto const& path = s.m_SceneManager.CurrentScenePath())
        {
            s.m_SelectedEntity = DuplicateEntity(s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, *path);
        }
        break;
    case EntityAction::SaveAsPrefab:
    {
        s.m_PendingPrefabRoot = s.m_SelectedEntity;
        std::string location;
        if (auto const mounts = s.m_Vfs.ListMounts(); !mounts.empty())
        {
            location = DialogDefaultLocation(mounts.front().m_RealDirectory) + "NewPrefab.asgeprefab";
        }
        SDL_ShowSaveFileDialog(
            OnFileDialogResult, &s.m_SavePrefabDialogResult, s.m_Window,
            kPrefabFileFilters, 1, location.empty() ? nullptr : location.c_str());
        break;
    }
    case EntityAction::ComponentsChanged:
        // A newly-added Sprite/Animation/AudioSource has nothing
        // resolved yet -- called here rather than unconditionally every
        // frame so a component that's still unresolved (missing mount,
        // bad path) doesn't re-log the same failure every single frame.
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        break;
    case EntityAction::None:
        break;
    }

    {
        std::string chosenPath;
        if (DrainFileDialogResult(s.m_SavePrefabDialogResult, chosenPath) && !chosenPath.empty())
        {
            fs::path path = chosenPath;
            if (path.extension() != ".asgeprefab") path += ".asgeprefab";
            auto const alive = s.m_SceneManager.GetRegistry().AllEntities();
            if (std::find(alive.begin(), alive.end(), s.m_PendingPrefabRoot) == alive.end())
            {
                LOG_WARNING("The entity to save as a prefab no longer exists -- nothing saved");
            }
            else if (auto const saved = asge::game::scene::SceneSerializer(s.m_Vfs).SavePrefab(
                         s.m_SceneManager.GetRegistry(), s.m_PendingPrefabRoot, path); !saved)
            {
                saved.LogError();
            }
            else if (auto const virtualPath = RegisterPrefabFile(s.m_Vfs, path); !virtualPath.empty())
            {
                s.m_Assets.ReloadAsset(virtualPath, s.m_SceneManager.GetRegistry()); // drop a stale cached copy of an overwritten prefab
                LOG_INFO("Saved prefab ", virtualPath);
            }
            s.m_PendingPrefabRoot = asge::ecs::Entity::Null();
        }
    }

    // Phase 7: browse what's known (scene usage + "Load Asset..."
    // imports) instead of typing/memorizing a virtual path. Clicking an
    // entry no longer assigns it to the selected entity -- it just
    // opens the Asset Inspector below on that entry; a Sprite gets its
    // texture by picking one at Add Component time instead (see
    // Inspector.hpp's DrawInspectorPanel).
    auto const assetBrowserResult = DrawBottomPanel(
        s.m_SceneManager.GetRegistry(), s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_Window, freshHasProject, s.m_SelectedAsset);
    if (assetBrowserResult.m_Pick.m_Kind != AssetPickKind::None) s.m_SelectedAsset = assetBrowserResult.m_Pick;
    if (!assetBrowserResult.m_OpenClipSet.empty())
    {
        auto const real = s.m_Vfs.Resolve(assetBrowserResult.m_OpenClipSet);
        if (real.IsOk()) { OpenAnimClipSet(real.Value()); s.m_ShowClipSet = true; }
        else real.LogError();
    }
    if (!assetBrowserResult.m_OpenPrefab.empty())
    {
        OpenPrefabEditor(s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), assetBrowserResult.m_OpenPrefab);
    }
    DrawPrefabEditor(s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry());
    if (!assetBrowserResult.m_OpenStateMachine.empty())
    {
        auto const real = s.m_Vfs.Resolve(assetBrowserResult.m_OpenStateMachine);
        if (real.IsOk()) { OpenAnimGraph(real.Value()); s.m_ShowAnimGraph = true; }
        else real.LogError();
    }
    DrawAssetInspectorPanel(
        s.m_SelectedAsset, s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_AudioDevice, s.m_SceneManager.GetRegistry(),
        assetBrowserResult.m_OpenCreateClip);
    if (TakeClipTemplatesDirty()) SaveProjectNow(s); // a template was registered -- keep the project file's list in step

    // Phase 14: an asset row's "Create Entity"/"Attach To" context menu
    // -- same "goes through the same Registry calls gameplay code uses"
    // as Phase 13's New Child, plus the RenderInfo auto-attach for a
    // Sprite (see AttachAssetComponent).
    switch (assetBrowserResult.m_ContextAction)
    {
    case AssetContextAction::CreateEntity:
    {
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            AttachAssetComponent(
                s.m_SceneManager.GetRegistry(), created.Value(),
                assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            s.m_SelectedEntity = created.Value(); // "directly opens the inspector panel" -- Inspector shows whatever's selected
            // A freshly-attached Sprite/Animation/AudioSource has nothing
            // resolved yet (m_Texture etc. stay null) until this runs --
            // same reasoning as EntityAction::ComponentsChanged above.
            s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
        break;
    }
    case AssetContextAction::AttachTo:
        AttachAssetComponent(
            s.m_SceneManager.GetRegistry(), assetBrowserResult.m_ContextTarget,
            assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
        s.m_SelectedEntity = assetBrowserResult.m_ContextTarget;
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case AssetContextAction::InstantiatePrefab:
    {
        auto const& scenePath = s.m_SceneManager.CurrentScenePath();
        auto prefab = s.m_Assets.GetScenePrefab(assetBrowserResult.m_ContextPath);
        if (!prefab) { prefab.LogError(); break; }
        if (!scenePath) break;

        auto root = asge::game::scene::SceneSerializer(s.m_Vfs).Instantiate(
            s.m_SceneManager.GetRegistry(), prefab.Value()->Get());
        if (!root) { root.LogError(); break; }

        TagSceneSubtree(s.m_SceneManager.GetRegistry(), root.Value(), *scenePath);
        s.m_SelectedEntity = root.Value();
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    }
    case AssetContextAction::ReloadAsset:
        s.m_Assets.ReloadAsset(assetBrowserResult.m_ContextPath, s.m_SceneManager.GetRegistry());
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        break;
    case AssetContextAction::None:
        break;
    }

    if (s.m_ShowBuildOutput) DrawBuildOutputPanel(s.m_ShowBuildOutput);
    if (s.m_ShowAnimGraph)
    {
        asge::game::components::Animator* liveAnimator = nullptr;
        if (auto a = s.m_SceneManager.GetRegistry().GetComponent<asge::game::components::Animator>(s.m_SelectedEntity))
            liveAnimator = &a.Value().get();
        DrawAnimGraphPanel(s.m_ShowAnimGraph, s.m_Window, s.m_AnimPreview, liveAnimator, s.m_Vfs, s.m_Assets, s.m_SceneManager.GetRegistry());
    }
    else s.m_AnimPreview = false;
    if (s.m_AnimPreview != IsAnimPreviewing())
    {
        if (s.m_AnimPreview) BeginAnimPreview(s.m_SceneManager.GetRegistry());
        else EndAnimPreview(s.m_SceneManager.GetRegistry());
    }
    // Not while building: the module may be half written
    if (s.m_ShowQuestEditor && s.m_CppBuild.GetState() != CppBuild::State::Building)
        RefreshQuestModule(s.m_CurrentProject ? FindCppModule(s.m_CurrentProject->m_FilePath).value_or(std::filesystem::path{}) : std::filesystem::path{});
    DrawQuestEditorPanel(s.m_ShowQuestEditor, s.m_Window, s.m_Vfs);
    if (s.m_ShowClipSet) DrawAnimClipSetPanel(s.m_ShowClipSet, s.m_Window, s.m_Vfs, s.m_Assets, s.m_SceneManager.GetRegistry());

    // Flushes this frame's gizmo-drag/inspector edits (and any Hierarchy
    // reparenting) from Transform's Local into its World fields -- every
    // overlay below and RenderPipeline itself read World only, and
    // neither one runs this (see examples/*/Game.cpp for the same
    // per-frame call gameplay code has to make of its own accord).
    // Phase 17: panels place/resize their children first, so the same
    // propagation pass below carries the result into World (see
    // UILayoutSystem's own doc comment).
    asge::game::systems::UILayoutSystem(s.m_SceneManager.GetRegistry());
    asge::game::systems::TransformPropagationSystem(s.m_SceneManager.GetRegistry());

    // Phase 4: viewport overlays, so a position/collider is readable
    // directly off the scene instead of only through the inspector.
    // GetBackgroundDrawList() renders behind every ImGui window/panel,
    // in front of the sprites RenderPipeline draws below.
    DrawWorldGrid(s.m_VideoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), s.m_GridSpacing);
    DrawColliderOverlays(s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry(), ImGui::GetBackgroundDrawList());
    DrawTranslateGizmo(
        s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, ImGui::GetBackgroundDrawList());
    DrawGameWindowPreview(
        s.m_VideoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), s.m_TargetGameWidth, s.m_TargetGameHeight);
    DrawCameraOverlays(
        s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry(), ImGui::GetBackgroundDrawList(),
        s.m_TargetGameWidth, s.m_TargetGameHeight);
    // Shown for the selected entity's Path regardless of whether
    // "Select Waypoints" mode is active, so placed waypoints stay
    // visible once selection ends, not just while adding them -- unless
    // the entity is disabled, same as the Collider/Camera overlays.
    if (auto path = s.m_SceneManager.GetRegistry().GetComponent<Path>(s.m_SelectedEntity);
        path && !s.m_SceneManager.GetRegistry().IsDisabled(s.m_SelectedEntity))
    {
        if (auto route = s.m_SceneManager.GetRegistry().GetComponent<Transform>(s.m_SelectedEntity))
        {
            DrawPathFollowerGhosts(
                s.m_VideoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), s.m_SceneManager.GetRegistry(),
                s.m_SelectedEntity, s.m_WaypointEdit.m_PreviewProgress);
            DrawPathWaypointOverlay(
                s.m_VideoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), route.Value().get(),
                path.Value().get(), s.m_WaypointEdit.m_Active,
                s.m_WaypointEdit.m_Active && s.m_WaypointEdit.m_Entity == s.m_SelectedEntity ? s.m_WaypointEdit.m_SelectedIndex : -1);
        }
    }

    // The selected follower's heading arrow, hidden while it is disabled like the other overlays.
    if (!s.m_SceneManager.GetRegistry().IsDisabled(s.m_SelectedEntity))
    {
        DrawPathFollowerHeading(
            s.m_VideoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), s.m_SceneManager.GetRegistry(), s.m_SelectedEntity,
            s.m_WaypointEdit.m_PreviewProgress);
    }

    ImGui::Render();

    // The editor hijacks IRenderer's camera for its own free-roam pan/
    // zoom navigation rather than following a components::Camera entity
    // -- without this, RenderSystem's screen-space content would stay
    // glued to the window's own raw corner regardless of where that
    // navigation is currently looking, instead of panning/zooming
    // together with everything else (see ScreenSpaceCamera's own doc
    // comment). CameraSystem never overwrites this camera in the editor
    // (resources::ActiveCamera is never set here), so the value read
    // here is exactly what RenderSystem will see.
    s.m_SceneManager.GetRegistry().SetResource(
        asge::game::resources::ScreenSpaceCamera{ s.m_VideoSys.GetRenderer().GetCamera() });

    s.m_VideoSys.GetRenderer().Clear({ 15, 15, 20, 255 });
    // Not RenderPipeline: AnimatorSystem only runs while the Animation Graph's preview is on
    if (IsAnimPreviewing()) asge::game::systems::AnimatorSystem(s.m_SceneManager.GetRegistry(), asge::time::DeltaTime());
    asge::game::systems::CameraSystem(
        s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer(), asge::time::DeltaTime());
    asge::game::systems::RenderSystem(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), s.m_Renderer);
    s.m_VideoSys.GetRenderer().Present();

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
