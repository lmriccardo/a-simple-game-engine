#include "App/Modals/Modals.hpp"

#include <imgui.h>

#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Transform.hpp>

#include "Cpp/CppBuild.hpp"
#include "Cpp/CppProject.hpp"
#include "Cpp/Toolchain.hpp"
#include "Project/ProjectManager.hpp"

namespace fs = std::filesystem;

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
