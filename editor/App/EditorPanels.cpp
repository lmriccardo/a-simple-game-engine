#include "App/EditorPanels.hpp"

#include <imgui.h>

#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Components/AudioSource.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/NavArea.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>
#include <ASGE/Game/Utils/SpriteGeometry.hpp>

#include "Cpp/CppBuild.hpp"
#include "Designers/AnimGraph/AnimGraphPanel.hpp"
#include "Designers/Quest/QuestEditorPanel.hpp"
#include "Panels/AnimClipSetPanel.hpp"
#include "Panels/AnimPreview.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/AssetInspector.hpp"
#include "Panels/BottomPanel.hpp"
#include "Panels/BuildOutputPanel.hpp"
#include "Panels/Inspector.hpp"
#include "Panels/NavGridPreview.hpp"
#include "Platform/FileDialog.hpp"
#include "Project/EntityGroups.hpp"
#include "Project/EntityOps.hpp"
#include "Project/PrefabEditor.hpp"
#include "Project/SceneOps.hpp"

namespace fs = std::filesystem;
using asge::game::components::Transform;
using asge::game::components::Path;
using asge::game::components::Sprite;
using asge::game::components::AudioSource;
using asge::game::components::RenderInfo;
using asge::game::components::AttachChild;
using asge::game::components::DetachChild;
using asge::ecs::components::DestroyEntityGraph;

EntityListResult DrawEntityPanel( EditorState& s )
{
    // Phase 3: entity list panel drives the same selection state as
    // viewport picking (Phase 2) -- one selection state, two input paths.
    auto entityListResult = DrawEntityListPanel(
        s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, s.m_FreshHasProject,
        GroupsFor(s.m_SceneManager.CurrentScenePath().value_or(std::string{})), s.m_Prefs.m_Dock,
        s.m_KeyAction == EditorAction::CreateGroup, s.m_KeyAction == EditorAction::CollapseAll,
        CollectAdditiveEntities(s.m_SceneManager, s.m_CurrentProject ? &*s.m_CurrentProject : nullptr));
    // Entity shortcuts become the same result the panel's buttons and context menu report.
    bool const hasSelection = s.m_SelectedEntity != asge::ecs::Entity::Null();
    auto const keyHierarchyAction = [&]( HierarchyAction inAction )
    {
        if (!hasSelection || entityListResult.m_Action != HierarchyAction::None) return;
        entityListResult.m_Action = inAction;
        entityListResult.m_Target = s.m_SelectedEntity;
    };
    switch (s.m_KeyAction.value_or(EditorAction::Count))
    {
        case EditorAction::CreateEntity:    entityListResult.m_CreateClicked |= s.m_FreshHasProject; break;
        case EditorAction::CreateUIElement: entityListResult.m_CreateUIElementClicked |= s.m_FreshHasProject; break;
        case EditorAction::CreatePath:      entityListResult.m_CreatePathClicked |= s.m_FreshHasProject; break;
        case EditorAction::NewChild:        keyHierarchyAction(HierarchyAction::NewChild); break;
        case EditorAction::DeleteEntity:    keyHierarchyAction(HierarchyAction::Remove); break;
        case EditorAction::DetachEntity:    keyHierarchyAction(HierarchyAction::Detach); break;
        default: break;
    }
    if (entityListResult.m_GroupsChanged) MarkActiveSceneDirty(s.m_CurrentProject);
    if (entityListResult.m_CreateClicked)
    {
        // Phase 5: "Create entity" goes through the same Registry::
        // CreateEntity() + AddComponent() gameplay code uses -- no
        // separate editor-only construction API. A bare Transform is
        // the minimum needed for the new entity to be visible/pickable
        // here; SceneId tags it into the active scene so Save doesn't
        // silently drop it (see DuplicateEntity's own comment).
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
    }

    if (entityListResult.m_CreatePathClicked)
    {
        // A route entity: a Transform plus a Path whose waypoint 0 sits
        // on the entity's own origin, with a second point so the spline
        // exists straight away. Followers are dragged under it later.
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            auto& registry = s.m_SceneManager.GetRegistry();
            registry.AddComponent<Transform>(created.Value(), Transform{});
            registry.AddComponent<asge::game::components::Name>(created.Value(), asge::game::components::Name{"Path"});
            Path path;
            path.m_Waypoints = { asge::math::Float2{0.0f, 0.0f}, asge::math::Float2{100.0f, 0.0f} };
            RebuildPath(path);
            registry.AddComponent<Path>(created.Value(), path);
            if (auto const& scenePath = s.m_SceneManager.CurrentScenePath())
            {
                registry.AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*scenePath});
            }
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
    }

    return entityListResult;
}

void ApplyHierarchyAction( EditorState& s, EntityListResult const& entityListResult )
{
    // Phase 13: New Child/Detach/Remove (the Entities tree's row context
    // menu) and Reparent (a row dropped onto another) -- same "goes
    // through the same Registry/Hierarchy calls gameplay code uses" as
    // Create Entity above.
    switch (entityListResult.m_Action)
    {
    case HierarchyAction::NewChild:
    {
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            AttachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_Target, created.Value());
            s.m_SelectedEntity = created.Value();
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
        break;
    }
    case HierarchyAction::Detach:
        DetachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case HierarchyAction::Remove:
    {
        DestroyEntityGraph(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        // Remove can take out a whole subtree at once -- selectedEntity
        // might have been one of its descendants, not just the
        // right-clicked entity itself, so re-check aliveness rather than
        // only comparing against m_Target (same check DuplicateEntity
        // already does for the same reason).
        auto const alive = s.m_SceneManager.GetRegistry().AllEntities();
        if (std::find(alive.begin(), alive.end(), s.m_SelectedEntity) == alive.end())
        {
            s.m_SelectedEntity = asge::ecs::Entity::Null();
        }
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    }
    case HierarchyAction::Reparent:
        AttachChild(s.m_SceneManager.GetRegistry(), entityListResult.m_NewParent, entityListResult.m_Target);
        SnapFollowerToPathStart(s.m_SceneManager.GetRegistry(), entityListResult.m_Target);
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case HierarchyAction::None:
        break;
    }
}

namespace
{

// Applies a NavArea "Fit to ..." click, a fresh NavArea or a cell size change
void UpdateNavAreaSize(
    EditorState& s, std::optional<asge::game::components::NavArea> const& inBefore,
    InspectorResult const& inResult ) noexcept
{
    using asge::game::components::NavArea;
    using NavFit = InspectorResult::NavFit;

    auto& registry = s.m_SceneManager.GetRegistry();
    auto const entity = s.m_SelectedEntity;
    auto area = registry.GetComponent<NavArea>(entity);
    if (!area) return;

    // World size last fitted: cells round up, so recomputing from them alone would grow the area
    static std::pair<asge::ecs::Entity, asge::math::Float2> s_Fitted{ asge::ecs::Entity::Null(), { 0.0f, 0.0f } };

    float cell = area.Value().get().m_Resolution;
    asge::math::Float2 const window{ static_cast<float>(s.m_TargetGameWidth), static_cast<float>(s.m_TargetGameHeight) };
    std::optional<asge::math::Float2> size;

    if (!inBefore)
    {
        cell = s.m_GridSpacing;
        size = window;
    }
    else if (inResult.m_NavFit == NavFit::Window) size = window;
    else if (inResult.m_NavFit == NavFit::Sprite)
    {
        auto const sprite = registry.GetComponent<asge::game::components::Sprite>(entity);
        auto const transform = registry.GetComponent<Transform>(entity);
        std::optional<asge::math::Rect> drawn;
        if (sprite && transform) drawn = asge::game::utils::SpriteGetDstRect(sprite.Value().get(), transform.Value().get());
        if (!drawn)
        {
            LOG_WARNING("Fit to Sprite needs a Transform and a loaded Sprite texture");
            return;
        }
        area.Value().get().m_Origin = { drawn->m_X, drawn->m_Y };
        size = asge::math::Float2{ drawn->m_Width, drawn->m_Height };
    }
    else if (inResult.m_NavFit == NavFit::Image)
    {
        auto const texture = s.m_Assets.GetTexture(inResult.m_NavFitImage, s.m_VideoSys.GetRenderer());
        if (!texture)
        {
            texture.LogError();
            return;
        }
        auto const pixels = texture.Value()->Size();
        size = asge::math::Float2{ static_cast<float>(pixels.x()), static_cast<float>(pixels.y()) };
    }
    else if (cell != inBefore->m_Resolution) // same area, new cell size
    {
        float const old = inBefore->m_Resolution;
        auto const& shape = inBefore->m_Shape;
        bool const known = s_Fitted.first == entity
            && NavCells(s_Fitted.second.x(), old) == shape.x() && NavCells(s_Fitted.second.y(), old) == shape.y();
        size = known ? s_Fitted.second : asge::math::Float2{ shape.x() * old, shape.y() * old };
    }

    if (!size) return;
    FitNavArea(registry, entity, *size, cell);
    s_Fitted = { entity, *size };
}

}

void DrawInspectorSection( EditorState& s )
{
    using asge::game::components::NavArea;
    std::optional<NavArea> navBefore;
    if (auto const area = s.m_SceneManager.GetRegistry().GetComponent<NavArea>(s.m_SelectedEntity))
        navBefore = area.Value().get();
    auto const selectedBefore = s.m_SelectedEntity;

    auto inspectorResult = DrawInspectorPanel(
        s.m_SceneManager.GetRegistry(), s.m_SelectedEntity,
        KnownTexturePaths(s.m_SceneManager.GetRegistry()),
        KnownAudioPaths(s.m_SceneManager.GetRegistry()),
        KnownFontPaths(s.m_SceneManager.GetRegistry()),
        s.m_WaypointEdit, s.m_ColliderDraw,
        s.m_CurrentProject ? &s.m_CurrentProject->m_CollisionLayers : nullptr, &s.m_Prefs.m_Dock);

    if (inspectorResult.m_FieldChanged) MarkActiveSceneDirty(s.m_CurrentProject);
    if (s.m_SelectedEntity == selectedBefore) UpdateNavAreaSize(s, navBefore, inspectorResult);
    if (inspectorResult.m_LayersChanged)
    {
        SaveProjectNow(s);
        SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
    }
    if (inspectorResult.m_Action == EntityAction::None && s.m_SelectedEntity != asge::ecs::Entity::Null())
    {
        if (s.m_KeyAction == EditorAction::DuplicateEntity) inspectorResult.m_Action = EntityAction::Duplicate;
        else if (s.m_KeyAction == EditorAction::SaveAsPrefab) inspectorResult.m_Action = EntityAction::SaveAsPrefab;
    }

    switch (inspectorResult.m_Action)
    {
    case EntityAction::Delete:
        if (auto const destroyResult = s.m_SceneManager.GetRegistry().DestroyEntity(s.m_SelectedEntity); !destroyResult)
        {
            destroyResult.LogError();
        }
        s.m_SelectedEntity = asge::ecs::Entity::Null();
        break;
    case EntityAction::Duplicate:
        if (auto const& path = s.m_SceneManager.CurrentScenePath())
        {
            s.m_SelectedEntity = DuplicateEntity(s.m_SceneManager.GetRegistry(), s.m_SelectedEntity, *path);
        }
        break;
    case EntityAction::SaveAsPrefab:
    {
        s.m_PendingPrefabRoot = s.m_SelectedEntity;
        std::string location;
        if (auto const mounts = s.m_Vfs.ListMounts(); !mounts.empty())
        {
            location = DialogDefaultLocation(mounts.front().m_RealDirectory) + "NewPrefab.asgeprefab";
        }
        SDL_ShowSaveFileDialog(
            OnFileDialogResult, &s.m_SavePrefabDialogResult, s.m_Window,
            kPrefabFileFilters, 1, location.empty() ? nullptr : location.c_str());
        break;
    }
    case EntityAction::ComponentsChanged:
        // A newly-added Sprite/Animation/AudioSource has nothing
        // resolved yet -- called here rather than unconditionally every
        // frame so a component that's still unresolved (missing mount,
        // bad path) doesn't re-log the same failure every single frame.
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        break;
    case EntityAction::None:
        break;
    }

    {
        std::string chosenPath;
        if (DrainFileDialogResult(s.m_SavePrefabDialogResult, chosenPath) && !chosenPath.empty())
        {
            fs::path path = chosenPath;
            if (path.extension() != ".asgeprefab") path += ".asgeprefab";
            auto const alive = s.m_SceneManager.GetRegistry().AllEntities();
            if (std::find(alive.begin(), alive.end(), s.m_PendingPrefabRoot) == alive.end())
            {
                LOG_WARNING("The entity to save as a prefab no longer exists -- nothing saved");
            }
            else if (auto const saved = asge::game::scene::SceneSerializer(s.m_Vfs).SavePrefab(
                         s.m_SceneManager.GetRegistry(), s.m_PendingPrefabRoot, path); !saved)
            {
                saved.LogError();
            }
            else if (auto const virtualPath = RegisterPrefabFile(s.m_Vfs, path); !virtualPath.empty())
            {
                s.m_Assets.ReloadAsset(virtualPath, s.m_SceneManager.GetRegistry()); // drop a stale cached copy of an overwritten prefab
                LOG_INFO("Saved prefab ", virtualPath);
            }
            s.m_PendingPrefabRoot = asge::ecs::Entity::Null();
        }
    }
}

void DrawAssetsSection( EditorState& s )
{
    // Phase 7: browse what's known (scene usage + "Load Asset..."
    // imports) instead of typing/memorizing a virtual path. Clicking an
    // entry no longer assigns it to the selected entity -- it just
    // opens the Asset Inspector below on that entry; a Sprite gets its
    // texture by picking one at Add Component time instead (see
    // Inspector.hpp's DrawInspectorPanel).
    auto const assetBrowserResult = DrawBottomPanel(
        s.m_SceneManager.GetRegistry(), s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_Window, s.m_FreshHasProject, s.m_SelectedAsset);
    if (assetBrowserResult.m_Pick.m_Kind != AssetPickKind::None) s.m_SelectedAsset = assetBrowserResult.m_Pick;
    if (!assetBrowserResult.m_OpenClipSet.empty())
    {
        auto const real = s.m_Vfs.Resolve(assetBrowserResult.m_OpenClipSet);
        if (real.IsOk()) { OpenAnimClipSet(real.Value()); s.m_ShowClipSet = true; }
        else real.LogError();
    }
    if (!assetBrowserResult.m_OpenPrefab.empty())
    {
        OpenPrefabEditor(s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), assetBrowserResult.m_OpenPrefab);
    }
    if (DrawPrefabEditor(s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_SceneManager.GetRegistry(),
            s.m_CurrentProject ? &s.m_CurrentProject->m_CollisionLayers : nullptr))
    {
        SaveProjectNow(s);
        SyncCppProject(*s.m_CurrentProject, s.m_Vfs);
    }
    if (!assetBrowserResult.m_OpenStateMachine.empty())
    {
        auto const real = s.m_Vfs.Resolve(assetBrowserResult.m_OpenStateMachine);
        if (real.IsOk()) { OpenAnimGraph(real.Value()); s.m_ShowAnimGraph = true; }
        else real.LogError();
    }
    DrawAssetInspectorPanel(
        s.m_SelectedAsset, s.m_Vfs, s.m_Assets, s.m_VideoSys.GetRenderer(), s.m_AudioDevice, s.m_SceneManager.GetRegistry(),
        assetBrowserResult.m_OpenCreateClip);
    if (TakeClipTemplatesDirty()) SaveProjectNow(s); // a template was registered -- keep the project file's list in step

    // Phase 14: an asset row's "Create Entity"/"Attach To" context menu
    // -- same "goes through the same Registry calls gameplay code uses"
    // as Phase 13's New Child, plus the RenderInfo auto-attach for a
    // Sprite (see AttachAssetComponent).
    switch (assetBrowserResult.m_ContextAction)
    {
    case AssetContextAction::CreateEntity:
    {
        auto created = s.m_SceneManager.GetRegistry().CreateEntity();
        if (created)
        {
            s.m_SceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
            AttachAssetComponent(
                s.m_SceneManager.GetRegistry(), created.Value(),
                assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
            if (auto const& path = s.m_SceneManager.CurrentScenePath())
            {
                s.m_SceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                    created.Value(), asge::game::scene::SceneId{*path});
            }
            s.m_SelectedEntity = created.Value(); // "directly opens the inspector panel" -- Inspector shows whatever's selected
            // A freshly-attached Sprite/Animation/AudioSource has nothing
            // resolved yet (m_Texture etc. stay null) until this runs --
            // same reasoning as EntityAction::ComponentsChanged above.
            s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
            MarkActiveSceneDirty(s.m_CurrentProject);
        }
        else created.LogError();
        break;
    }
    case AssetContextAction::AttachTo:
        AttachAssetComponent(
            s.m_SceneManager.GetRegistry(), assetBrowserResult.m_ContextTarget,
            assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
        s.m_SelectedEntity = assetBrowserResult.m_ContextTarget;
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    case AssetContextAction::InstantiatePrefab:
    {
        auto const& scenePath = s.m_SceneManager.CurrentScenePath();
        auto prefab = s.m_Assets.GetScenePrefab(assetBrowserResult.m_ContextPath);
        if (!prefab) { prefab.LogError(); break; }
        if (!scenePath) break;

        auto root = asge::game::scene::SceneSerializer(s.m_Vfs).Instantiate(
            s.m_SceneManager.GetRegistry(), prefab.Value()->Get());
        if (!root) { root.LogError(); break; }

        TagSceneSubtree(s.m_SceneManager.GetRegistry(), root.Value(), *scenePath);
        s.m_SelectedEntity = root.Value();
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        MarkActiveSceneDirty(s.m_CurrentProject);
        break;
    }
    case AssetContextAction::ReloadAsset:
        s.m_Assets.ReloadAsset(assetBrowserResult.m_ContextPath, s.m_SceneManager.GetRegistry());
        s.m_Assets.ResolveAssets(s.m_SceneManager.GetRegistry(), s.m_VideoSys.GetRenderer());
        break;
    case AssetContextAction::None:
        break;
    }
}

void DrawDesignerPanels( EditorState& s )
{
    if (s.m_ShowBuildOutput) DrawBuildOutputPanel(s.m_ShowBuildOutput);
    if (s.m_ShowAnimGraph)
    {
        asge::game::components::Animator* liveAnimator = nullptr;
        if (auto a = s.m_SceneManager.GetRegistry().GetComponent<asge::game::components::Animator>(s.m_SelectedEntity))
            liveAnimator = &a.Value().get();
        DrawAnimGraphPanel(s.m_ShowAnimGraph, s.m_Window, s.m_AnimPreview, liveAnimator, s.m_Vfs, s.m_Assets, s.m_SceneManager.GetRegistry());
    }
    else s.m_AnimPreview = false;
    if (s.m_AnimPreview != IsAnimPreviewing())
    {
        if (s.m_AnimPreview) BeginAnimPreview(s.m_SceneManager.GetRegistry());
        else EndAnimPreview(s.m_SceneManager.GetRegistry());
    }
    // Not while building: the module may be half written
    if (s.m_ShowQuestEditor && s.m_CppBuild.GetState() != CppBuild::State::Building)
        RefreshQuestModule(s.m_CurrentProject ? FindCppModule(s.m_CurrentProject->m_FilePath).value_or(std::filesystem::path{}) : std::filesystem::path{});
    DrawQuestEditorPanel(s.m_ShowQuestEditor, s.m_Window, s.m_Vfs);
    {
        auto const names = s.m_CurrentProject ? s.m_CurrentProject->m_CollisionLayers : DefaultCollisionLayers();
        if (s.m_CurrentProject && SyncNavLayerCount(s.m_SceneManager.GetRegistry(), names))
            MarkActiveSceneDirty(s.m_CurrentProject);
        if (s.m_ShowNavGrid) DrawNavGridPreview(s.m_ShowNavGrid, s.m_SceneManager.GetRegistry(), names);
    }
    if (s.m_ShowClipSet) DrawAnimClipSetPanel(s.m_ShowClipSet, s.m_Window, s.m_Vfs, s.m_Assets, s.m_SceneManager.GetRegistry());
}
