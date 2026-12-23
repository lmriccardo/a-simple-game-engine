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

void DrawCreateProjectModal( EditorState& s )
{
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
}

void DrawCreateSceneModal( EditorState& s )
{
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
}

void DrawSceneModals( EditorState& s )
{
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
    s.m_FreshHasProject = s.m_CurrentProject.has_value();
    s.m_FreshHasActiveScene = s.m_CurrentProject
        && s.m_CurrentProject->m_ActiveSceneIndex >= 0
        && s.m_CurrentProject->m_ActiveSceneIndex < static_cast<int>( s.m_CurrentProject->m_Scenes.size() );

    // View > Scene's Rename and Delete modals. Opened from flags set in the
    // menu: an InputText inside a menu loses its commit when the menu
    // closes, and a popup opened from inside one closes with it.
    if ( ImGui::BeginPopupModal( "Rename Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
    {
        if ( !s.m_FreshHasActiveScene )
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
        if ( !s.m_FreshHasActiveScene )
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
}
