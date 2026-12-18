#pragma once

#include <ASGE/Core/Strings.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief Linear velocity, in units per second.
 *
 * The rate of change of position; MovementSystem applies it to the Transform.
 */
struct Velocity
{
    float m_DX{0.0f}; // change in X per second
    float m_DY{0.0f}; // change in Y per second
};

}

ASGE_REFLECT( asge::game::components::Velocity,
    &T::m_DX,
    &T::m_DY );
