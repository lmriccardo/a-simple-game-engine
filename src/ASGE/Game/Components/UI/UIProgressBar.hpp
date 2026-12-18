#pragma once

#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Events/Signal.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief Direction in which a UIProgressBar's fill grows as its value increases.
 *
 * Named for where the fill starts and where it ends.
 */
enum class FillDirection
{
    LeftToRight,
    RightToLeft,
    TopToBottom,
    BottomToTop
};

/**
 * @brief UI component for a bar that fills between a minimum and a maximum value.
 *
 * The serializable fields configure range, start value, step and colors; the
 * runtime fields track the current value and expose signals for value changes
 * and for reaching the maximum.
 */
struct UIProgressBar
{
    using Color  = graphics::RGBA_Color;
    using Signal = asge::events::Signal<float>;

    // Serializable fields
    FillDirection   m_Direction         { FillDirection::LeftToRight };          // Direction the fill grows
    float           m_Min               { 0.0f };                                // Value of an empty bar
    float           m_Max               { 1.0f };                                // Value of a full bar
    float           m_Start             { 0.0f };                                // Value the bar starts at
    float           m_DefaultStep       { 0.1f };                                // Amount Step(bar) advances by
    Color           m_BackgroundColor   { graphics::colors::s_DarkGray };        // Color of the empty part
    Color           m_FillColor         { graphics::colors::s_Magenta };         // Color of the filled part
    Color           m_BorderColor       { graphics::colors::s_LightGray };       // Outline color

    // Runtime-only fields
    float m_CurrValue   { 0.0f };  // Current value, between m_Min and m_Max
    bool  m_IsAtMax     { false }; // Whether the maximum was reached

    Signal m_OnValueChange{};      // Emitted with the new value after each change
    Signal m_OnMaxReached{};       // Emitted with the value when m_Max is reached

    /** @brief Called after a scene load: the bar starts at m_Start. */
    void AfterLoad() noexcept { m_CurrValue = m_Start; }
};

/**
 * @brief Advances the bar by @p inStep and emits m_OnValueChange with the new value.
 *
 * The value is clamped to [m_Min, m_Max]; nothing happens if it doesn't change or the
 * maximum was already reached. On reaching m_Max, m_OnMaxReached is emitted instead.
 */
void Step( UIProgressBar& inBar, float inStep ) noexcept;

/**
 * @brief Advances the bar by its m_DefaultStep.
 *
 * See the overload taking an explicit step.
 */
void Step( UIProgressBar& inBar ) noexcept;

}

ASGE_REFLECT_ENUM( asge::game::components::FillDirection,
    asge::reflection::Named( "LeftToRight", T::LeftToRight ),
    asge::reflection::Named( "RightToLeft", T::RightToLeft ),
    asge::reflection::Named( "TopToBottom", T::TopToBottom ),
    asge::reflection::Named( "BottomToTop", T::BottomToTop ) );

// The current value, flags and signals are runtime state.
ASGE_REFLECT( asge::game::components::UIProgressBar,
    &T::m_Direction, &T::m_Min, &T::m_Max, &T::m_Start, &T::m_DefaultStep,
    &T::m_BackgroundColor, &T::m_FillColor, &T::m_BorderColor );
