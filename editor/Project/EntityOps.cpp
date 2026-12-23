#include "Project/EntityOps.hpp"

#include <tuple>
#include <type_traits>
#include <vector>

#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/AudioSource.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>

#include "Viewport/ViewportOverlay.hpp"

using asge::game::components::Path;
using asge::game::components::PathFollow;
using asge::game::components::Transform;
using asge::game::components::Sprite;
using asge::game::components::AudioSource;
using asge::game::components::RenderInfo;
using asge::game::components::AttachChild;

namespace
{
/**
 * @brief Copies every serializable component inSource has onto a freshly
 *        created entity, tagged with inScenePath's SceneId so it's included
 *        in ActiveEntities()/SaveScene() alongside everything else -- the
 *        same fold-over-SerializableComponents pattern SceneManager itself
 *        already uses for its own save-snapshot and cross-scene copies
 *        (SceneId isn't serializable data, so that generic copy can't
 *        carry it; this tags it separately as the one extra step needed).
 *
 * Hierarchy is the one component NOT copied: its links are structure, not
 * data, so a verbatim copy would claim the source's parent, siblings and
 * children without being in any of their lists. Instead each child of
 * inSource is duplicated (recursively) and attached under the new entity,
 * and the copy is left a root -- DuplicateEntity attaches it to a parent.
 */
asge::ecs::Entity DuplicateSubtree(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSource, asge::str::String const& inScenePath ) noexcept
{
    auto created = inRegistry.CreateEntity();
    if ( !created ) return asge::ecs::Entity::Null();
    auto const copy = created.Value();

    std::apply( [&]( auto ... component )
    {
        ( [&]
        {
            using T = decltype(component);
            if constexpr ( !std::is_same_v<T, asge::ecs::components::Hierarchy> )
            {
                if ( inRegistry.HasComponent<T>( inSource ) )
                {
                    inRegistry.AddComponent<T>( copy, inRegistry.GetComponent<T>( inSource ).Value().get() );
                }
            }
        }(), ... );
    }, asge::game::components::SerializableComponents{} );

    inRegistry.AddComponent<asge::game::scene::SceneId>( copy, asge::game::scene::SceneId{ inScenePath } );

    std::vector<asge::ecs::Entity> children;
    asge::ecs::components::ForEachChild( inRegistry, inSource, [&]( asge::ecs::Entity inChild )
    { children.push_back( inChild ); } );
    for ( auto child : children )
    {
        auto const childCopy = DuplicateSubtree( inRegistry, child, inScenePath );
        if ( childCopy != asge::ecs::Entity::Null() ) AttachChild( inRegistry, copy, childCopy );
    }

    return copy;
}
}

void SnapFollowerToPathStart( asge::ecs::Registry& inRegistry, asge::ecs::Entity inFollower ) noexcept
{
    auto follow = inRegistry.GetComponent<PathFollow>( inFollower );
    auto transform = inRegistry.GetComponent<Transform>( inFollower );
    auto hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inFollower );
    if ( !follow || !transform || !hierarchy ) return;

    auto path = inRegistry.GetComponent<Path>( hierarchy.Value().get().m_Parent );
    if ( !path ) return;

    auto const pose = SamplePathPose( path.Value().get(), follow.Value().get(), 0.0f );
    if ( !pose ) return;

    transform.Value().get().m_LocalCoordinates = pose->m_Position;
    if ( pose->m_Rotation ) transform.Value().get().m_LocalRotation = *pose->m_Rotation;
    transform.Value().get().m_Dirty = true;
    follow.Value().get().m_Traveled = 0.0f;
    follow.Value().get().m_Finished = false;
}

asge::ecs::Entity DuplicateEntity(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSource, asge::str::String const& inScenePath ) noexcept
{
    auto const copy = DuplicateSubtree( inRegistry, inSource, inScenePath );
    if ( copy == asge::ecs::Entity::Null() ) return copy;

    if ( auto hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inSource );
         hierarchy && hierarchy.Value().get().m_Parent != asge::ecs::Entity::Null() )
    {
        AttachChild( inRegistry, hierarchy.Value().get().m_Parent, copy );
    }

    return copy;
}

void TagSceneSubtree(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inRoot, asge::str::String const& inScenePath ) noexcept
{
    inRegistry.AddComponent<asge::game::scene::SceneId>( inRoot, asge::game::scene::SceneId{ inScenePath } );
    std::vector<asge::ecs::Entity> children;
    asge::ecs::components::ForEachChild( inRegistry, inRoot, [&]( asge::ecs::Entity inChild )
    { children.push_back( inChild ); } );
    for ( auto child : children ) TagSceneSubtree( inRegistry, child, inScenePath );
}

void AttachAssetComponent(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity, AssetPickKind inKind, std::string const& inPath ) noexcept
{
    switch ( inKind )
    {
    case AssetPickKind::Texture:
    {
        Sprite sprite{};
        sprite.m_VirtualPath = inPath;
        inRegistry.AddComponent<Sprite>( inEntity, sprite );
        (void)inRegistry.GetOrAddComponent<RenderInfo>( inEntity );
        break;
    }
    case AssetPickKind::Animation:
        LOG_WARNING( "\"", inPath, "\" is a frame table: add an Animator and point it at a clip set that uses it" );
        break;
    case AssetPickKind::Audio:
    {
        AudioSource audioSource{};
        audioSource.m_VirtualClipPath = inPath;
        inRegistry.AddComponent<AudioSource>( inEntity, audioSource );
        break;
    }
    case AssetPickKind::Font:
        // A font path alone isn't a component to attach -- see AssetBrowser.hpp's
        // own doc comment for why the Fonts section offers no such menu item.
        break;
    case AssetPickKind::StateMachine:
    case AssetPickKind::ClipSet:
    case AssetPickKind::Prefab:
    case AssetPickKind::None:
        break;
    }
}
