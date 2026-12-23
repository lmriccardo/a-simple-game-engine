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

void DrawDeleteCppModal( EditorState& s )
{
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
}

void DrawSwitchToolchainModal( EditorState& s )
{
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
}

void DrawNewCppProjectModal( EditorState& s )
{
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
}
