#pragma once

#include <ASGE/Core/Events/Signal.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>
#include "Common.hpp"

namespace asge::game::components
{

/**
 * @brief A toggleable box, drawn and hit-tested like UIButton.
 *
 * A full checkbox is UICheckbox + Interactable (hover/held/click state) +
 * UIRect (its rectangular footprint); add UILabel for a caption alongside
 * it. RenderSystem's Draw(UIRect) picks m_BoxColors' m_Color/m_HoverColor/
 * m_PressedColor by the sibling Interactable's m_Hovered/m_Held (held wins,
 * same as UIButton), then draws an inset m_CheckColor square on top when
 * m_Checked is true. systems::UIInteractionSystem flips m_Checked and fires
 * m_OnToggled once, the frame that same Interactable transitions from held
 * to released while still hovered.
 */
struct UICheckbox
{
    // Serialized fields
    details::StateColors m_BoxColors;                                  // Box fill colors for normal, hover and pressed
    graphics::RGBA_Color m_CheckColor   { graphics::colors::s_Black }; // Color of the inset check square
    bool                 m_Checked      { false };                     // Whether the box is currently checked

    // Runtime attributes
    asge::events::Signal<bool> m_OnToggled; // Fires when new check state
};

}

ASGE_REFLECT( asge::game::components::UICheckbox,
    asge::reflection::Field<&T::m_BoxColors>( asge::game::scene::Inline{} ),
    &T::m_CheckColor, &T::m_Checked );
