#include "UISlider.hpp"

float asge::game::components::GetStep(UISlider const &inSlider, float inWidth) noexcept
{
    return ( inSlider.m_Max - inSlider.m_Min ) / inWidth;
}

asge::math::Float2 asge::game::components::GetThumbPosition(UISlider const &inSlider, math::Rect inOrigin) noexcept
{
    float const range = inSlider.m_Max - inSlider.m_Min;
    float const t = range > 0.0f
        ? std::clamp( ( inSlider.m_Value - inSlider.m_Min ) / range, 0.0f, 1.0f ) : 0.0f;

    // Thumb center: proportional along the width, vertically mid-rect.
    return math::Float2{ inOrigin.m_X + t * inOrigin.m_Width, inOrigin.m_Y + inOrigin.m_Height / 2.0f };
}
