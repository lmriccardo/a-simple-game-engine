#include "Viewport/ViewportRender.hpp"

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

void RenderViewport( EditorState& s )
{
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
}
