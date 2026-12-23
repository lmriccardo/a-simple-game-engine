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

void OpenRequestedPopups( EditorState& s )
{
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
}

void OpenRequestedDialogs( EditorState& s )
{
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
}
