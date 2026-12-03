#pragma once

#include <algorithm>
#include <vector>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>

namespace asge::game::resources
{

/**
 * @brief Registry-wide set of scene ids whose entities the gameplay systems skip.
 *
 * Game<TStateId> rewrites it every frame from the state stack: while a state
 * with PausesBelow() is on it, every live scene except that state's own is in
 * the set. Empty (the default) means nothing is frozen.
 */
struct FrozenScenes
{
    std::vector<str::String> m_Scenes; // Ids of the frozen scenes
};

/**
 * @brief True if inEntity belongs to a scene listed in FrozenScenes.
 *
 * Gameplay systems call it per entity and skip the entity when it is true.
 * False when the registry has no FrozenScenes resource, or the entity carries
 * no scene::SceneId (runtime-created entities are never frozen).
 */
[[nodiscard]] inline bool IsFrozen( ecs::Registry& inRegistry, ecs::Entity inEntity )
{
    auto frozen = inRegistry.GetResource<FrozenScenes>();
    if ( !frozen || frozen.Value().get().m_Scenes.empty() ) return false;

    auto scene = inRegistry.GetComponent<scene::SceneId>( inEntity );
    if ( !scene ) return false;

    auto const& ids = frozen.Value().get().m_Scenes;
    return std::find( ids.begin(), ids.end(), scene.Value().get().m_Path ) != ids.end();
}

}
