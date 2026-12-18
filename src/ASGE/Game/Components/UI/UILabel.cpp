#include "UILabel.hpp"

asge::str::String asge::game::components::ToString( VerticalAlign inAlign ) noexcept
{
    switch ( inAlign )
    {
    case VerticalAlign::Top:    return "top";
    case VerticalAlign::Center: return "center";
    case VerticalAlign::Bottom: return "bottom";
    }
    return "top";
}

asge::game::components::VerticalAlign
asge::game::components::FromString( str::StringView inStr ) noexcept
{
    if ( inStr == "top" )    return VerticalAlign::Top;
    if ( inStr == "center" ) return VerticalAlign::Center;
    if ( inStr == "bottom" ) return VerticalAlign::Bottom;
    return VerticalAlign::Top;
}
