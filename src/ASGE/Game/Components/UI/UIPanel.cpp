#include "UIPanel.hpp"

namespace
{

using namespace asge::game::components;

/**
 * @brief The serialized name of a PanelLayout.
 *
 * FromString() reads it back.
 */
asge::str::String ToString(PanelLayout inValue) noexcept
{
    switch ( inValue )
    {
    case PanelLayout::Absolute: return "Absolute";
    case PanelLayout::Grid: return "Grid";
    case PanelLayout::HStack: return "HStack";
    case PanelLayout::VStack: return "VStack";
    }

    return "Absolute";
}

/**
 * @brief Parses a PanelLayout name written by ToString().
 *
 * Anything unrecognized reads as Absolute.
 */
PanelLayout FromString(asge::str::String inValue) noexcept
{
    if ( inValue == "Absolute" ) return PanelLayout::Absolute;
    if ( inValue == "Grid" ) return PanelLayout::Grid;
    if ( inValue == "HStack" ) return PanelLayout::HStack;
    if ( inValue == "VStack" ) return PanelLayout::VStack;
    return PanelLayout::Absolute;
}

/**
 * @brief Writes an Absolute layout's fields.
 *
 * It has none, so nothing is written.
 */
void SerializeLayout( LayoutAbsolute inLayout, asge::formats::toml::TOMLTableView inTview ) {}

/**
 * @brief Writes a Grid layout's m_Rows and m_Cols into inTview.
 */
void SerializeLayout( LayoutGrid inLayout, asge::formats::toml::TOMLTableView inTview )
{
    inTview.Set( "m_Rows", inLayout.m_Rows).Set( "m_Cols", inLayout.m_Cols );
}

/**
 * @brief Writes an HStack layout's m_Cols into inTview.
 */
void SerializeLayout( LayoutHStack inLayout, asge::formats::toml::TOMLTableView inTview )
{
    inTview.Set( "m_Cols", inLayout.m_Cols);
}

/**
 * @brief Writes a VStack layout's m_Rows into inTview.
 */
void SerializeLayout( LayoutVStack inLayout, asge::formats::toml::TOMLTableView inTview )
{
    inTview.Set( "m_Rows", inLayout.m_Rows);
}

/**
 * @brief Writes the active layout's type and fields.
 *
 * The type name goes under m_LayoutType and the layout's own fields into a
 * "Layout" subtable of inTview.
 */
void SerializeLayoutSpec( LayoutSpec inSpec, asge::formats::toml::TOMLTableView inTview )
{
    std::visit( [&]( auto spec ) {
        inTview.Set( "m_LayoutType", ToString( LayoutType_v<decltype(spec)> ) );
        SerializeLayout( spec, inTview.Table( "Layout" ) ); 
    }, inSpec );
}

}

asge::game::components::PanelLayout 
asge::game::components::GetPanelLayout(UIPanel const &inPanel) noexcept
{
    return std::visit( [](auto spec){ return LayoutType_v<decltype( spec )>; }, inPanel.m_Layout );
}

void asge::game::scene::Serializer<asge::game::components::UIPanel>::ToToml(
    T inValue, asge::formats::toml::TOMLTableView inTview, SaveContext const& inCtx ) noexcept
{
    auto table = inTview.Table( str::String( kTableName ) );

    table.Set( "m_Background", static_cast<std::int64_t>( graphics::RGBATo32A( inValue.m_Background ) ) )
         .Set( "m_PaddingLeft", inValue.m_Padding.m_Left )
         .Set( "m_PaddingRight", inValue.m_Padding.m_Right )
         .Set( "m_PaddingTop", inValue.m_Padding.m_Top )
         .Set( "m_PaddingBottom", inValue.m_Padding.m_Bottom )
         .Set( "m_MarginLeft", inValue.m_Margin.m_Left )
         .Set( "m_MarginRight", inValue.m_Margin.m_Right )
         .Set( "m_MarginTop", inValue.m_Margin.m_Top )
         .Set( "m_MarginBottom", inValue.m_Margin.m_Bottom )
         .Set( "m_SpacingX", inValue.m_Spacing.x() )
         .Set( "m_SpacingY", inValue.m_Spacing.y() )
         .Set( "m_Border", inValue.m_Border )
         .Set( "m_BorderColor", static_cast<std::int64_t>( graphics::RGBATo32A( inValue.m_BorderColor ) ) );

    SerializeLayoutSpec( inValue.m_Layout, table );
}

asge::game::components::UIPanel
asge::game::scene::Serializer<asge::game::components::UIPanel>::FromToml(
    asge::formats::toml::TOMLTableView inTview, LoadContext const& inCtx ) noexcept
{
    auto table = inTview.Table( str::String( kTableName ) );

    components::UIPanel result;

    auto bColor = static_cast<std::int64_t>( graphics::RGBATo32A( result.m_Background ) );
    result.m_Background = graphics::C32AToRGBA( static_cast<graphics::Color32A>( table.Get("m_Background", bColor) ) );

    bColor = static_cast<std::int64_t>( graphics::RGBATo32A( result.m_BorderColor ) );
    result.m_BorderColor = graphics::C32AToRGBA( static_cast<graphics::Color32A>( table.Get("m_BorderColor", bColor) ) );
   
    // Older scenes stored one x/y pair per inset; it seeds both sides of that axis
    auto readInsets = [&]( char const* inName ) noexcept
    {
        std::string const n{ inName };
        float const x = table.Get( n + "X", 0.0f ), y = table.Get( n + "Y", 0.0f );
        return components::Insets{
            table.Get( n + "Left", x ), table.Get( n + "Right", x ),
            table.Get( n + "Top", y ), table.Get( n + "Bottom", y ) };
    };
    result.m_Padding = readInsets( "m_Padding" );
    result.m_Margin = readInsets( "m_Margin" );

    result.m_Spacing = math::Float2{
        table.Get( "m_SpacingX", result.m_Spacing.x() ), table.Get( "m_SpacingY", result.m_Spacing.y() )
    };

    result.m_Border = table.Get( "m_Border", result.m_Border );

    PanelLayout layoutT = FromString( table.Get( "m_LayoutType", str::String{"Absolute"} ) );
    auto layoutTable = table.Table( "Layout" );

    switch ( layoutT )
    {
    case PanelLayout::Absolute: result.m_Layout = LayoutAbsolute{}; break;
    case PanelLayout::Grid:
    {
        result.m_Layout = LayoutGrid{
            .m_Rows = layoutTable.Get( "m_Rows", LayoutGrid{}.m_Rows ),
            .m_Cols = layoutTable.Get( "m_Cols", LayoutGrid{}.m_Cols )
        };
        break;
    }
    case PanelLayout::HStack:
        result.m_Layout = LayoutHStack{ layoutTable.Get( "m_Cols", LayoutHStack{}.m_Cols ) };
        break;
    case PanelLayout::VStack:
        result.m_Layout = LayoutVStack{ layoutTable.Get( "m_Rows", LayoutVStack{}.m_Rows ) };
        break;
    }

    return result;
}
