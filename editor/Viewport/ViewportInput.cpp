#include "Viewport/ViewportInput.hpp"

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

void HealEditModes( EditorState& s )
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
}

void ProcessEvents( EditorState& s )
{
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
}
