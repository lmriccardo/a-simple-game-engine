#include "App/DialogResults.hpp"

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

void HandleDialogResults( EditorState& s )
{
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
}
