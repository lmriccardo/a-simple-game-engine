#include "App/UICreateDraft.hpp"

#include <algorithm>
#include <cstdint>

asge::math::Float2 DefaultUISize( UIElementType inType ) noexcept
{
    switch ( inType )
    {
    case UIElementType::Checkbox: return asge::game::ui::consts::kCheckboxSize;
    case UIElementType::Slider:   return asge::game::ui::consts::kSliderSize;
    case UIElementType::Panel:    return asge::game::ui::consts::kPanelSize;
    case UIElementType::ProgressBar: return asge::game::ui::consts::kProgressBarSize;
    case UIElementType::Button:
    case UIElementType::Label:    break;
    }
    return asge::game::ui::consts::kButtonSize;
}

asge::graphics::RGBA_Color ColorFromFloat4( float const inRGBA[4] ) noexcept
{
    auto const toU8 = []( float inV ) noexcept
    { return static_cast<std::uint8_t>( std::clamp( inV, 0.0f, 1.0f ) * 255.0f + 0.5f ); };
    return { toU8( inRGBA[0] ), toU8( inRGBA[1] ), toU8( inRGBA[2] ), toU8( inRGBA[3] ) };
}

void FloatFromColor( asge::graphics::RGBA_Color inColor, float outRGBA[4] ) noexcept
{
    outRGBA[0] = inColor.r / 255.0f;
    outRGBA[1] = inColor.g / 255.0f;
    outRGBA[2] = inColor.b / 255.0f;
    outRGBA[3] = inColor.a / 255.0f;
}
