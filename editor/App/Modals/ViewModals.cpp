#include "App/Modals/Modals.hpp"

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

void DrawGridModal( EditorState& s )
{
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
}

void DrawGameWindowModal( EditorState& s )
{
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
}
