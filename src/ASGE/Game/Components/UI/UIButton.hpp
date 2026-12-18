#pragma once

#include <ASGE/Core/Events/Signal.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>
#include "Common.hpp"

namespace asge::game::components
{

/**
 * @brief The click-signal and fill-color half of a clickable UI widget.
 *
 * A full button is UIButton + Interactable (hover/held/click state) +
 * UIRect (its rectangular footprint); add UILabel for a text caption.
 * RenderSystem's Draw(UIRect) picks m_Colors' m_Color/m_HoverColor/
 * m_PressedColor by the sibling Interactable's m_Hovered/m_Held (held wins),
 * and systems::UIInteractionSystem fires m_OnClick once, the frame that same
 * Interactable transitions from held to released while still hovered.
 */
struct UIButton
{
    // Serialized
    details::StateColors m_Colors; // Fill colors for normal, hover and pressed

    // Runtime
    asge::events::Signal<> m_OnClick{}; // Fired by systems::UIInteractionSystem on click
};

}

ASGE_REFLECT( asge::game::components::UIButton,
    asge::reflection::Field<&T::m_Colors>( asge::game::scene::Inline{} ) );
