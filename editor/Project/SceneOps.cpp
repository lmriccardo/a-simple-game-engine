#include "Project/SceneOps.hpp"

#include <algorithm>
#include <utility>

#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>

#include "Panels/AssetBrowser.hpp"
#include "Project/EntityGroups.hpp"

using asge::game::components::Sprite;
using asge::game::components::RenderInfo;

void MarkActiveSceneDirty( std::optional<Project>& inProject ) noexcept
{
    if ( !inProject ) return;
    if ( inProject->m_ActiveSceneIndex < 0
      || inProject->m_ActiveSceneIndex >= static_cast<int>( inProject->m_Scenes.size() ) ) return;
    inProject->m_Scenes[inProject->m_ActiveSceneIndex].m_Dirty = true;
}

asge::BoolResult SaveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::filesystem::path const& inPath ) noexcept
{
    asge::game::scene::SaveContext ctx;
    asge::game::systems::ClearUIStatePreviews( inSceneManager.GetRegistry() ); // a previewed look must not be saved as the widget's own
    auto result = inSceneManager.SaveScene( inPath, &ctx );
    if ( !result ) return result;

    auto const key = inSceneManager.CurrentScenePath().value_or( inPath.string() );
    if ( auto groups = SaveGroupsFile( inPath, GroupsFor( key ), ctx ); !groups ) groups.LogError();
    return result;
}

void RenameActiveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::string const& inNewPath ) noexcept
{
    if ( auto const& current = inSceneManager.CurrentScenePath() ) RenameGroupScene( *current, inNewPath );
    inSceneManager.RenameActiveScene( inNewPath );
}

bool LoadAdditiveScene(
    ProjectScene const& inScene, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept
{
    auto const result = inSceneManager.LoadSceneAdditiveFromFile( inScene.m_Path );
    if ( !result ) { result.LogError(); return false; }
    inAssets.ResolveAssets( inSceneManager.GetRegistry(), inRenderer );
    RegisterSceneAssets( inSceneManager.GetRegistry() );
    return true;
}

void LoadActiveScreenLayers(
    Project& ioProject, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept
{
    if ( ioProject.m_ActiveSceneIndex < 0 || ioProject.m_ActiveSceneIndex >= static_cast<int>( ioProject.m_Scenes.size() ) ) return;

    auto const& active = ioProject.m_Scenes[ioProject.m_ActiveSceneIndex];
    if ( active.m_Kind != SceneKind::Screen ) return;

    for ( auto& scene : ioProject.m_Scenes )
    {
        bool const attached = std::find( active.m_Layers.begin(), active.m_Layers.end(), scene.m_Name ) != active.m_Layers.end();
        if ( scene.m_Kind == SceneKind::Layer && attached ) scene.m_Additive = LoadAdditiveScene( scene, inSceneManager, inAssets, inRenderer );
    }
}

void UnloadAdditiveScenes( Project& ioProject, asge::game::scene::SceneManager& inSceneManager ) noexcept
{
    auto const live = inSceneManager.AdditiveScenes(); // a copy, since each unload edits the original
    for ( auto const& path : live )
    {
        inSceneManager.UnloadAdditiveScene( path );
        GroupsFor( path ).clear(); // their handles may predate a snapshot restore; activating the scene re-reads the groups file
    }
    for ( auto& scene : ioProject.m_Scenes ) scene.m_Additive = false;
}

int FirstPrimaryScene( Project const& inProject ) noexcept
{
    for ( std::size_t i = 0; i < inProject.m_Scenes.size(); ++i )
    {
        if ( inProject.m_Scenes[i].m_Kind == SceneKind::Screen ) return static_cast<int>( i );
    }
    return inProject.m_Scenes.empty() ? -1 : 0;
}

std::vector<AdditiveSceneEntities> CollectAdditiveEntities(
    asge::game::scene::SceneManager const& inSceneManager, Project const* inProject ) noexcept
{
    std::vector<AdditiveSceneEntities> result;
    for ( auto const& path : inSceneManager.AdditiveScenes() )
    {
        std::string name = std::filesystem::path( path ).stem().string();
        if ( inProject )
        {
            for ( auto const& scene : inProject->m_Scenes )
            {
                if ( scene.m_Path.string() == path ) name = scene.m_Name;
            }
        }
        result.push_back( { std::move( name ), inSceneManager.EntitiesInScene( path ) } );
    }
    return result;
}

void SwitchToScene(
    Project& inOutProject, int inNewIndex,
    asge::game::scene::SceneManager& inSceneManager, asge::game::asset::AssetManager& inAssets,
    asge::video::IRenderer& inRenderer, asge::ecs::Entity& ioSelected ) noexcept
{
    if ( inOutProject.m_ActiveSceneIndex >= 0
      && inOutProject.m_ActiveSceneIndex < static_cast<int>( inOutProject.m_Scenes.size() ) )
    {
        auto& current = inOutProject.m_Scenes[inOutProject.m_ActiveSceneIndex];
        if ( current.m_Dirty )
        {
            auto const saveResult = SaveSceneWithGroups( inSceneManager, current.m_Path );
            if ( saveResult ) current.m_Dirty = false; else saveResult.LogError();
        }
    }

    UnloadAdditiveScenes( inOutProject, inSceneManager ); // the new scene may itself be a layer shown here

    auto const& target = inOutProject.m_Scenes[inNewIndex];
    asge::game::scene::LoadContext loadCtx;
    auto const loadResult = inSceneManager.LoadSceneFromFile( target.m_Path, &loadCtx );
    if ( !loadResult )
    {
        loadResult.LogError();
        return;
    }

    inOutProject.m_ActiveSceneIndex = inNewIndex;
    ioSelected = asge::ecs::Entity::Null();
    ResetEntityDisplayIds();

    // Restored from an in-memory snapshot: its entities got new handles, so the
    // groups follow them. Read from disk for the first time: the groups come from
    // the file stored beside it. (Anything else -- already active -- keeps its groups.)
    auto& sceneGroups = GroupsFor( target.m_Path.string() );
    if ( auto const restored = inSceneManager.TakeRestoredEntities(); !restored.empty() )
        RemapGroupMembers( sceneGroups, restored );
    else if ( sceneGroups.empty() )
        sceneGroups = LoadGroupsFile( target.m_Path, loadCtx );

    inAssets.ResolveAssets( inSceneManager.GetRegistry(), inRenderer );
    RegisterSceneAssets( inSceneManager.GetRegistry() );

    // Phase 14: a scene saved before RenderInfo existed (or a Sprite that
    // otherwise ended up on an entity without going through this editor's
    // own Add Component/Create Entity/Attach To, which already attach one --
    // see AttachAssetComponent) can have a Sprite with no RenderInfo. Give
    // it the same default those paths do, and persist it back to this
    // scene's own file immediately -- a one-time fixup per file, not
    // something that should need a second silent "it's dirty now" save
    // later to actually land on disk.
    bool migratedRenderInfo = false;
    for ( auto [entity, sprite] : inSceneManager.GetRegistry().View<Sprite>() )
    {
        (void)sprite;
        if ( inSceneManager.GetRegistry().HasComponent<RenderInfo>( entity ) ) continue;
        (void)inSceneManager.GetRegistry().GetOrAddComponent<RenderInfo>( entity );
        migratedRenderInfo = true;
    }
    if ( migratedRenderInfo )
    {
        auto const saveResult = SaveSceneWithGroups( inSceneManager, target.m_Path );
        if ( !saveResult ) saveResult.LogError();
    }

    LoadActiveScreenLayers( inOutProject, inSceneManager, inAssets, inRenderer );
}

bool CreateSceneInProject(
    Project& inOutProject, std::string const& inName,
    asge::game::scene::SceneManager& inSceneManager, SceneKind inKind ) noexcept
{
    if ( inOutProject.m_ActiveSceneIndex >= 0
      && inOutProject.m_ActiveSceneIndex < static_cast<int>( inOutProject.m_Scenes.size() ) )
    {
        auto& active = inOutProject.m_Scenes[inOutProject.m_ActiveSceneIndex];
        if ( active.m_Dirty )
        {
            auto const saveResult = SaveSceneWithGroups( inSceneManager, active.m_Path );
            if ( saveResult ) active.m_Dirty = false; else saveResult.LogError();
        }
    }

    auto const newPath = inOutProject.m_FilePath.parent_path() / ( inName + ".asgescene" );
    inOutProject.m_Scenes.push_back( ProjectScene{ inName, newPath, false, false, false, inKind } );
    inOutProject.m_ActiveSceneIndex = static_cast<int>( inOutProject.m_Scenes.size() ) - 1;

    // UnloadScene destroys the old scene's entities, so its groups would keep dead handles; drop
    // them, and switching back reads the groups stored beside the scene file.
    if ( auto const previous = inSceneManager.CurrentScenePath() ) GroupsFor( *previous ).clear();
    UnloadAdditiveScenes( inOutProject, inSceneManager );
    inSceneManager.UnloadScene();
    inSceneManager.RenameActiveScene( newPath.string() );
    GroupsFor( newPath.string() ).clear();
    auto const saveResult = SaveSceneWithGroups( inSceneManager, newPath );
    if ( !saveResult )
    {
        saveResult.LogError();
        return false;
    }
    LOG_INFO( "Scene created at ", newPath.string() );
    return true;
}
