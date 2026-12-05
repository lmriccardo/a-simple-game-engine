#include "UIStateAppearance.hpp"

namespace
{

using namespace asge::game::components;

constexpr char const* kStateNames[]{ "Normal", "Hover", "Pressed", "Disabled" };

std::int64_t Pack( asge::graphics::RGBA_Color inColor ) noexcept
{
    return static_cast<std::int64_t>( asge::graphics::RGBATo32A( inColor ) );
}

asge::graphics::RGBA_Color Unpack( std::int64_t inValue ) noexcept
{
    return asge::graphics::C32AToRGBA( static_cast<asge::graphics::Color32A>( inValue ) );
}

}

void asge::game::scene::Serializer<asge::game::components::UIStateAppearance>::ToToml(
    T inValue, asge::formats::toml::TOMLTableView inTview, SaveContext const& inCtx ) noexcept
{
    auto table = inTview.Table( str::String( kTableName ) );

    for ( std::size_t i = 0; i < inValue.m_Looks.size(); ++i )
    {
        if ( !inValue.m_Looks[i] ) continue;
        auto const& look = *inValue.m_Looks[i];

        auto state = table.Table( kStateNames[i] );
        if ( !look.m_VirtualPath.empty() ) state.Set<std::string>( "m_VirtualPath", look.m_VirtualPath );
        if ( look.m_Tint ) state.Set( "m_Tint", Pack( *look.m_Tint ) );
        if ( look.m_TextColor ) state.Set( "m_TextColor", Pack( *look.m_TextColor ) );
        state.Set( "m_TextOffsetX", look.m_TextOffset.x() ).Set( "m_TextOffsetY", look.m_TextOffset.y() );

        if ( look.m_SourceRect )
        {
            state.Table( "SourceRect" )
                 .Set( "x", look.m_SourceRect->m_X ).Set( "y", look.m_SourceRect->m_Y )
                 .Set( "w", look.m_SourceRect->m_Width ).Set( "h", look.m_SourceRect->m_Height );
        }
    }
}

asge::game::components::UIStateAppearance
asge::game::scene::Serializer<asge::game::components::UIStateAppearance>::FromToml(
    asge::formats::toml::TOMLTableView inTview, LoadContext const& inCtx ) noexcept
{
    auto table = inTview.Table( str::String( kTableName ) );

    components::UIStateAppearance result;
    for ( std::size_t i = 0; i < result.m_Looks.size(); ++i )
    {
        if ( !table.HasTable( kStateNames[i] ) ) continue;
        auto state = table.Table( kStateNames[i] );

        UIStateLook look;
        look.m_VirtualPath = state.Get<std::string>( "m_VirtualPath", std::string{} );
        look.m_TextOffset = math::Float2{ state.Get( "m_TextOffsetX", 0.0f ), state.Get( "m_TextOffsetY", 0.0f ) };

        constexpr std::int64_t kUnset = -1; // not a valid packed color: they are 32-bit unsigned
        if ( auto tint = state.Get( "m_Tint", kUnset ); tint != kUnset ) look.m_Tint = Unpack( tint );
        if ( auto text = state.Get( "m_TextColor", kUnset ); text != kUnset ) look.m_TextColor = Unpack( text );

        if ( state.HasTable( "SourceRect" ) )
        {
            auto rect = state.Table( "SourceRect" );
            look.m_SourceRect = math::Rect{
                rect.Get( "x", 0.0f ), rect.Get( "y", 0.0f ), rect.Get( "w", 0.0f ), rect.Get( "h", 0.0f ) };
        }

        result.m_Looks[i] = std::move( look );
    }

    return result;
}
