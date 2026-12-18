#include "SceneManager.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include <ASGE/Core/ECS/Hierarchy.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>

void asge::game::scene::SceneManager::CopyEntityComponents(
    ecs::Registry const &inSrc, ecs::Entity inSrcEntity,
    ecs::Registry &inDst, ecs::Entity inDstEntity) const noexcept
{
    std::apply( [&]( auto ... component )
        {
            ( [&]
              {
                  using T = decltype(component);
                  if ( inSrc.HasComponent<T>(inSrcEntity) )
                  {
                      inDst.AddComponent<T>( inDstEntity, inSrc.GetComponent<T>(inSrcEntity).Value().get() );
                  }
              }(), ... );
        }, components::SerializableComponents{} );
}

asge::Result<std::unordered_map<asge::ecs::Entity, asge::ecs::Entity>>
asge::game::scene::SceneManager::CopyEntities(
    ecs::Registry const &inSrc, std::vector<ecs::Entity> const &inEntities, ecs::Registry &inDst) const noexcept
{
    std::unordered_map<ecs::Entity, ecs::Entity> copies;
    for ( auto entity : inEntities )
    {
        auto newEntity = inDst.CreateEntity();
        if ( !newEntity ) return Result<std::unordered_map<ecs::Entity, ecs::Entity>>::Err( newEntity.Error() );

        CopyEntityComponents( inSrc, entity, inDst, newEntity.Value() );
        copies.emplace( entity, newEntity.Value() );
    }

    for ( auto const& [ source, copy ] : copies )
    {
        auto links = inDst.GetComponent<ecs::components::Hierarchy>( copy );
        if ( !links ) continue;

        auto const remap = [&]( ecs::Entity& inLink )
        {
            auto const it = copies.find( inLink );
            inLink = it == copies.end() ? ecs::Entity::Null() : it->second;
        };
        auto& hierarchy = links.Value().get();
        remap( hierarchy.m_Parent );
        remap( hierarchy.m_FirstChild );
        remap( hierarchy.m_LastChild );
        remap( hierarchy.m_NextSibling );
        remap( hierarchy.m_PrevSibling );
    }

    return Result<std::unordered_map<ecs::Entity, ecs::Entity>>::Ok( std::move( copies ) );
}

void asge::game::scene::SceneManager::SuspendScene(str::String const &inSceneId) noexcept
{
    ecs::Registry snapshot;
    auto const entities = EntitiesInScene( inSceneId );
    if ( auto copies = CopyEntities( m_Registry, entities, snapshot ); !copies ) copies.LogError();
    else m_SuspendedHandles.insert_or_assign( inSceneId, std::move( copies.Value() ) );

    for ( auto entity : entities )
    {
        if ( auto result = m_Registry.DestroyEntity( entity ); !result ) result.LogError();
    }

    m_Snapshots.insert_or_assign( inSceneId, std::move( snapshot ) );
}

void asge::game::scene::SceneManager::RestoreScene(
    str::String const &inSceneId, ecs::Registry const &inSnapshot) noexcept
{
    auto copies = CopyEntities( inSnapshot, inSnapshot.AllEntities(), m_Registry );
    if ( !copies ) { copies.LogError(); return; }

    for ( auto const& [ source, copy ] : copies.Value() )
    {
        if ( auto tagResult = m_Registry.AddComponent<SceneId>( copy, SceneId{ inSceneId } ); !tagResult )
        {
            tagResult.LogError();
        }
    }

    // Compose "handle before suspending -> snapshot copy" with "snapshot copy
    // -> handle now", so callers holding old handles can find their entities.
    if ( auto suspended = m_SuspendedHandles.find( inSceneId ); suspended != m_SuspendedHandles.end() )
    {
        for ( auto const& [ before, snapshotCopy ] : suspended->second )
        {
            if ( auto now = copies.Value().find( snapshotCopy ); now != copies.Value().end() )
            {
                m_RestoredEntities[before] = now->second;
            }
        }
        m_SuspendedHandles.erase( suspended );
    }
}

asge::BoolResult asge::game::scene::SceneManager::LoadScene(
    str::String const &inVirtualPath, LoadContext* outCtx) noexcept
{
    if ( outCtx ) *outCtx = {};
    return LoadSceneCommon( inVirtualPath, [&]( ecs::Registry& inRegistry )
    {
        return m_Serializer.Load( inRegistry, inVirtualPath, outCtx );
    } );
}

asge::BoolResult asge::game::scene::SceneManager::LoadSceneFromFile(
    filesystem::Path const &inPath, LoadContext* outCtx) noexcept
{
    if ( outCtx ) *outCtx = {};
    return LoadSceneCommon( inPath.string(), [&]( ecs::Registry& inRegistry )
    {
        return m_Serializer.LoadFromFile( inRegistry, inPath, outCtx );
    } );
}

std::unordered_map<asge::ecs::Entity, asge::ecs::Entity>
asge::game::scene::SceneManager::TakeRestoredEntities() noexcept
{
    return std::exchange( m_RestoredEntities, {} );
}

asge::BoolResult asge::game::scene::SceneManager::LoadAndTag(
    str::String const &inSceneId, std::function<BoolResult( ecs::Registry& )> const &inLoad) noexcept
{
    // SceneSerializer::Load/LoadFromFile only ever create new entities and
    // only ever roll back ones they created this call on failure, so a
    // failed load can't disturb entities that are already live.
    auto const before = m_Registry.AllEntities();
    auto result = inLoad( m_Registry );
    if ( !result ) return result;

    // Tag every entity the load just created (present now, absent before).
    for ( auto entity : m_Registry.AllEntities() )
    {
        bool const isNew = std::find( before.begin(), before.end(), entity ) == before.end();
        if ( !isNew ) continue;

        if ( auto tagResult = m_Registry.AddComponent<SceneId>( entity, SceneId{ inSceneId } ); !tagResult )
        {
            tagResult.LogError(); // not fatal to the load itself, but leaves this entity untaggable
        }
    }
    return BoolResult::Ok();
}

asge::BoolResult asge::game::scene::SceneManager::LoadSceneAdditive(
    str::String const &inVirtualPath, LoadContext* outCtx) noexcept
{
    return LoadAdditiveCommon( inVirtualPath, outCtx, [&]( ecs::Registry& inRegistry )
    {
        return m_Serializer.Load( inRegistry, inVirtualPath, outCtx );
    } );
}

asge::BoolResult asge::game::scene::SceneManager::LoadSceneAdditiveFromFile(
    filesystem::Path const &inPath, LoadContext* outCtx) noexcept
{
    return LoadAdditiveCommon( inPath.string(), outCtx, [&]( ecs::Registry& inRegistry )
    {
        return m_Serializer.LoadFromFile( inRegistry, inPath, outCtx );
    } );
}

asge::BoolResult asge::game::scene::SceneManager::LoadAdditiveCommon(
    str::String const &inVirtualPath, LoadContext* outCtx,
    std::function<BoolResult( ecs::Registry& )> const &inLoad) noexcept
{
    if ( outCtx ) *outCtx = {};
    m_RestoredEntities.clear();

    if ( m_CurrentScenePath && *m_CurrentScenePath == inVirtualPath ) return BoolResult::Ok();
    if ( std::find( m_AdditiveScenes.begin(), m_AdditiveScenes.end(), inVirtualPath ) != m_AdditiveScenes.end() )
        return BoolResult::Ok();

    if ( auto snapshotIt = m_Snapshots.find( inVirtualPath ); snapshotIt != m_Snapshots.end() )
    {
        auto snapshot = std::move( snapshotIt->second );
        m_Snapshots.erase( snapshotIt );
        RestoreScene( inVirtualPath, snapshot );
    }
    else if ( auto result = LoadAndTag( inVirtualPath, inLoad ); !result )
    {
        return result;
    }

    m_AdditiveScenes.push_back( inVirtualPath );
    return BoolResult::Ok();
}

void asge::game::scene::SceneManager::UnloadAdditiveScene(str::String const &inVirtualPath) noexcept
{
    auto const it = std::find( m_AdditiveScenes.begin(), m_AdditiveScenes.end(), inVirtualPath );
    if ( it == m_AdditiveScenes.end() ) return;

    for ( auto entity : EntitiesInScene( inVirtualPath ) )
    {
        if ( auto result = m_Registry.DestroyEntity( entity ); !result ) result.LogError();
    }
    m_AdditiveScenes.erase( it );
}

asge::BoolResult asge::game::scene::SceneManager::LoadSceneCommon(
    str::String const &inSceneId, std::function<BoolResult( ecs::Registry& )> const &inLoad) noexcept
{
    m_RestoredEntities.clear();

    if ( m_CurrentScenePath && *m_CurrentScenePath == inSceneId )
        return BoolResult::Ok(); // already active

    // Snapshotted from an earlier visit -- restore its live-mutated state
    // in-memory instead of rereading (and losing that state) from disk.
    if ( auto snapshotIt = m_Snapshots.find( inSceneId ); snapshotIt != m_Snapshots.end() )
    {
        auto snapshot = std::move( snapshotIt->second );
        m_Snapshots.erase( snapshotIt );

        if ( m_CurrentScenePath ) SuspendScene( *m_CurrentScenePath );

        RestoreScene( inSceneId, snapshot );
        m_CurrentScenePath = inSceneId;
        return BoolResult::Ok();
    }

    if ( std::find( m_AdditiveScenes.begin(), m_AdditiveScenes.end(), inSceneId ) != m_AdditiveScenes.end() )
        return BoolResult::Err( make_error_code( errors::SceneError::SceneLoadedAdditively ), inSceneId );

    // Not resident anywhere -- load straight into the shared Registry,
    // alongside whatever's still live from the outgoing scene (if any).
    if ( auto result = LoadAndTag( inSceneId, inLoad ); !result ) return result;

    // Only now, with the new scene confirmed loaded, suspend the outgoing
    // one -- keeps only one scene's entities live in the Registry at a time
    // without disturbing anything on a failed load.
    if ( m_CurrentScenePath ) SuspendScene( *m_CurrentScenePath );

    m_CurrentScenePath = inSceneId;
    return BoolResult::Ok();
}

void asge::game::scene::SceneManager::UnloadScene() noexcept
{
    if ( !m_CurrentScenePath ) return;

    for ( auto entity : EntitiesInScene( *m_CurrentScenePath ) )
    {
        if ( auto result = m_Registry.DestroyEntity( entity ); !result ) result.LogError();
    }

    m_CurrentScenePath.reset();
}

void asge::game::scene::SceneManager::RenameActiveScene(str::String const &inNewVirtualPath) noexcept
{
    for ( auto entity : ActiveEntities() ) // old path's entities, read before we change it below
    {
        if ( auto sceneId = m_Registry.GetComponent<SceneId>( entity ) )
        {
            sceneId.Value().get().m_Path = inNewVirtualPath;
        }
    }
    m_CurrentScenePath = inNewVirtualPath;
}

asge::BoolResult asge::game::scene::SceneManager::SaveScene(
    filesystem::Path const &inPath, SaveContext* outCtx) const noexcept
{
    // SceneSerializer::Save has no notion of "just these entities" -- it
    // serializes a whole Registry -- so build a scratch one holding a copy
    // of just the active scene's entities and hand that to it instead.
    ecs::Registry snapshot;
    auto copies = CopyEntities( m_Registry, ActiveEntities(), snapshot );
    if ( !copies ) return BoolResult::Err( copies.Error() );

    SaveContext snapshotCtx;
    if ( auto result = m_Serializer.Save( snapshot, inPath, outCtx ? &snapshotCtx : nullptr ); !result ) return result;

    // The serializer numbered the snapshot's copies; report the live entities instead.
    if ( outCtx )
    {
        outCtx->m_Ids.clear();
        for ( auto const& [ live, copy ] : copies.Value() )
        {
            if ( auto it = snapshotCtx.m_Ids.find( copy ); it != snapshotCtx.m_Ids.end() ) outCtx->m_Ids[live] = it->second;
        }
    }
    return BoolResult::Ok();
}

void asge::game::scene::SceneManager::EvictCachedScene(str::String const &inVirtualPath) noexcept
{
    if ( m_CurrentScenePath && *m_CurrentScenePath == inVirtualPath ) return; // active scene isn't "cached"
    m_Snapshots.erase( inVirtualPath );
    m_SuspendedHandles.erase( inVirtualPath );
}

void asge::game::scene::SceneManager::ClearCache() noexcept
{
    m_Snapshots.clear();
    m_SuspendedHandles.clear();
}

std::size_t asge::game::scene::SceneManager::CachedSceneCount() const noexcept
{
    return m_Snapshots.size();
}

void asge::game::scene::SceneManager::RequestLoad(str::String const &inVirtualPath) noexcept
{
    m_PendingKind = PendingKind::Load;
    m_PendingPath = inVirtualPath;
}

void asge::game::scene::SceneManager::RequestUnload() noexcept
{
    m_PendingKind = PendingKind::Unload;
    m_PendingPath.clear();
}

void asge::game::scene::SceneManager::RequestLoadAdditive(str::String const &inVirtualPath) noexcept
{
    m_PendingAdditive.emplace_back( true, inVirtualPath );
}

void asge::game::scene::SceneManager::RequestUnloadAdditive(str::String const &inVirtualPath) noexcept
{
    m_PendingAdditive.emplace_back( false, inVirtualPath );
}

bool asge::game::scene::SceneManager::HasPendingTransition() const noexcept
{
    return m_PendingKind != PendingKind::None || !m_PendingAdditive.empty();
}

asge::BoolResult asge::game::scene::SceneManager::ApplyPendingTransition() noexcept
{
    // Take everything first so a failure can't leave requests stuck pending.
    auto const kind = std::exchange( m_PendingKind, PendingKind::None );
    auto const path = std::exchange( m_PendingPath, {} );
    auto const additive = std::exchange( m_PendingAdditive, {} );

    if ( kind == PendingKind::Unload ) UnloadScene();
    else if ( kind == PendingKind::Load )
    {
        if ( auto result = LoadScene( path ); !result ) return result;
    }

    for ( auto const& [ isLoad, additivePath ] : additive )
    {
        if ( !isLoad ) { UnloadAdditiveScene( additivePath ); continue; }
        if ( auto result = LoadSceneAdditive( additivePath ); !result ) return result;
    }
    return BoolResult::Ok();
}

std::vector<asge::ecs::Entity> asge::game::scene::SceneManager::EntitiesInScene(str::String const &inVirtualPath) const noexcept
{
    std::vector<ecs::Entity> result;
    for ( auto entity : m_Registry.AllEntities() )
    {
        auto sceneId = m_Registry.GetComponent<SceneId>( entity );
        if ( sceneId && sceneId.Value().get().m_Path == inVirtualPath ) result.push_back( entity );
    }
    return result;
}

std::vector<asge::ecs::Entity> asge::game::scene::SceneManager::ActiveEntities() const noexcept
{
    return m_CurrentScenePath ? EntitiesInScene( *m_CurrentScenePath ) : std::vector<ecs::Entity>{};
}

asge::Result<asge::ecs::Entity> asge::game::scene::SceneManager::CreateEntity() noexcept
{
    if ( !m_CurrentScenePath )
        return Result<ecs::Entity>::Err( make_error_code( errors::SceneError::NoActiveScene ) );

    auto entity = m_Registry.CreateEntity();
    if ( !entity ) return entity;

    if ( auto tagResult = m_Registry.AddComponent<SceneId>( entity.Value(), SceneId{ *m_CurrentScenePath } ); !tagResult )
        return Result<ecs::Entity>::Err( tagResult.Error() );

    return entity;
}

asge::Result<asge::ecs::Entity> asge::game::scene::SceneManager::Instantiate(
    game::asset::ScenePrefab const& inPrefab, std::optional<game::components::Transform> inTransform ) noexcept
{
    if ( !m_CurrentScenePath )
        return Result<ecs::Entity>::Err( make_error_code( errors::SceneError::NoActiveScene ) );

    // LoadAndTag tags every entity the instance created, descendants included
    ecs::Entity root = ecs::Entity::Null();
    auto loaded = LoadAndTag( *m_CurrentScenePath, [&]( ecs::Registry& inRegistry ) -> BoolResult
    {
        auto instance = m_Serializer.Instantiate( inRegistry, inPrefab, inTransform );
        if ( !instance ) return BoolResult::Err( instance.Error() );
        root = instance.Value();
        return BoolResult::Ok();
    } );
    if ( !loaded ) return Result<ecs::Entity>::Err( loaded.Error() );

    return Result<ecs::Entity>::Ok( root );
}

asge::Result<asge::ecs::Entity> asge::game::scene::SceneManager::DuplicateEntity( ecs::Entity inEntity ) noexcept
{
    if ( !m_CurrentScenePath )
        return Result<ecs::Entity>::Err( make_error_code( errors::SceneError::NoActiveScene ) );

    auto const alive = m_Registry.AllEntities();
    if ( std::find( alive.begin(), alive.end(), inEntity ) == alive.end() )
    {
        return Result<ecs::Entity>::Err(
            make_error_code( errors::EcsError::EntityIsNotAlive ),
            "Id " + std::to_string( inEntity.m_Index ) );
    }

    auto entity = m_Registry.CreateEntity();
    if ( !entity ) return entity;

    CopyEntityComponents( m_Registry, inEntity, m_Registry, entity.Value() );
    if ( auto links = m_Registry.GetComponent<ecs::components::Hierarchy>( entity.Value() ) )
    {
        links.Value().get() = ecs::components::Hierarchy{};
    }

    if ( auto tagResult = m_Registry.AddComponent<SceneId>( entity.Value(), SceneId{ *m_CurrentScenePath } ); !tagResult )
        return Result<ecs::Entity>::Err( tagResult.Error() );

    return entity;
}
