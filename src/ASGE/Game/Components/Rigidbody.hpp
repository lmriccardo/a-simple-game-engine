#pragma once

#include <ASGE/Core/Strings.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief Marks an entity as physics-driven.
 *
 * Subject to gravity and collision-resolution push-out, as opposed to
 * entities that merely have a Velocity (e.g. scripted movement) without being
 * a physics body.
 */
struct Rigidbody
{
    float m_Mass{1.0f};            // Relative mass; the heavier body yields less in a push-out
    bool  m_AffectedByGravity{true}; // Whether GravitySystem accelerates this entity downwards
};

}

ASGE_REFLECT( asge::game::components::Rigidbody,
    &T::m_Mass,
    &T::m_AffectedByGravity );
