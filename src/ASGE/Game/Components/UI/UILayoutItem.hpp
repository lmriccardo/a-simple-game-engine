#pragma once

#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief Where a child sits along one axis of a layout slot it doesn't fill.
 *
 * Only used on an axis whose UILayoutItem fill flag is off.
 */
enum class SlotAlign
{
    Start,  // Against the slot's left/top edge
    Center, // Centered in the slot
    End     // Against the slot's right/bottom edge
};

/**
 * @brief Per-child layout options.
 *
 * Read by systems::UILayoutSystem when the entity's parent is a UIPanel.
 *
 * Without this component a child stretches to fill its slot on both axes and
 * sits at the slot's start. With it, each axis is independent: m_FillX/m_FillY
 * stretch the child's UIRect to the slot, and an axis that doesn't fill keeps
 * the child's own size and is placed by m_AlignX/m_AlignY.
 */
struct UILayoutItem
{
    // Serialized fields
    bool        m_FillX  { true };               // Stretch the width to the slot
    bool        m_FillY  { true };               // Stretch the height to the slot
    SlotAlign   m_AlignX { SlotAlign::Start };   // Horizontal placement when not filling X
    SlotAlign   m_AlignY { SlotAlign::Start };   // Vertical placement when not filling Y
};

}

ASGE_REFLECT_ENUM( asge::game::components::SlotAlign,
    asge::reflection::Named( "Start", T::Start ),
    asge::reflection::Named( "Center", T::Center ),
    asge::reflection::Named( "End", T::End ) );

ASGE_REFLECT( asge::game::components::UILayoutItem,
    &T::m_FillX, &T::m_FillY, &T::m_AlignX, &T::m_AlignY );
