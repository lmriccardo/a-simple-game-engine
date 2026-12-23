#include "App/Huds.hpp"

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

void DrawHuds( EditorState& s )
{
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

            std::string const currentSceneName = s.m_FreshHasActiveScene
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
            if ( s.m_FreshHasActiveScene && s.m_CurrentProject->m_Scenes[s.m_CurrentProject->m_ActiveSceneIndex].m_Dirty )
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
}
