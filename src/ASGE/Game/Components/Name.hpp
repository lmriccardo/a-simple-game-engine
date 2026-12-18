#pragma once

#include <ASGE/Core/Strings.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief A human-readable label for an entity.
 *
 * Purely for debugging/editor display, never read by any gameplay system.
 */
struct Name
{
    str::String m_Name{}; // Freeform display label; empty means "unnamed"
};

}

ASGE_REFLECT( asge::game::components::Name,
    &T::m_Name );
