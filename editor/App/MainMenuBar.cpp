#include "App/MainMenuBar.hpp"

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

void DrawMainMenuBar( EditorState& s )
{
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
}

void RunMenuRequests( EditorState& s )
{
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
}
