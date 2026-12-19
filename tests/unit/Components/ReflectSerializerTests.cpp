#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace reflect_ser_test
{

struct Inner
{
    float m_A { 1.0f }; // Nested float
    bool  m_B { true }; // Nested bool
};

struct Sample
{
    int          m_Int   { 7 };       // Plain int
    std::uint8_t m_Byte  { 200 };     // Narrow unsigned
    float        m_Float { 2.5f };    // Plain float
    double       m_Dbl   { 0.25 };    // Plain double
    bool         m_Flag  { false };   // Plain bool
    std::string  m_Text  { "hi" };    // Plain string
    float        m_Renamed { 3.0f };  // Stored under another key
    int          m_Runtime { 42 };    // Reflected but not saved
    Inner        m_Inner {};          // Nested reflected class
};


enum class Side { Left, Right, Hidden };

struct Sided
{
    Side m_Side { Side::Right }; // Stored under its reflected name
};

struct Optioned
{
    std::optional<Inner> m_Maybe {};            // A subtable that exists only while engaged
    Side                 m_Number { Side::Left }; // Stored as its number
};

struct Listed
{
    std::vector<asge::math::Float2> m_Points {}; // Two parallel arrays
    std::vector<float>              m_Floats { 9.0f }; // A native array, non-empty default
    std::vector<std::string>        m_Names {};  // A native array of strings
    std::vector<Inner>              m_Items {};  // An array of tables
};

struct Packed
{
    asge::math::Float2         m_Pos  { 1.0f, 2.0f };       // Stored as m_PosX and m_PosY
    asge::graphics::RGBA_Color m_Tint { 10, 20, 30, 40 };   // Stored as one packed integer
    Inner                      m_Flat {};                   // Fields land in the parent table
    bool                       m_Loaded { false };          // Set by AfterLoad

    void AfterLoad() noexcept { m_Loaded = true; }
};

}

ASGE_REFLECT( reflect_ser_test::Inner, &T::m_A, &T::m_B );
ASGE_REFLECT( reflect_ser_test::Sample,
    &T::m_Int, &T::m_Byte, &T::m_Float, &T::m_Dbl, &T::m_Flag, &T::m_Text,
    asge::reflection::Field<&T::m_Renamed>( asge::game::scene::Key{ "Other" } ),
    asge::reflection::Field<&T::m_Runtime>( asge::game::scene::Transient{} ),
    &T::m_Inner );

ASGE_REFLECT_ENUM( reflect_ser_test::Side,
    asge::reflection::Named( "left", T::Left ), asge::reflection::Named( "right", T::Right ) );
ASGE_REFLECT( reflect_ser_test::Sided, &T::m_Side );
ASGE_REFLECT( reflect_ser_test::Optioned,
    asge::reflection::Field<&T::m_Maybe>( asge::game::scene::Key{ "Maybe" } ),
    asge::reflection::Field<&T::m_Number>( asge::game::scene::AsNumber{} ) );
ASGE_REFLECT( reflect_ser_test::Listed,
    asge::reflection::Field<&T::m_Points>( asge::game::scene::Key{ "m_Point" } ),
    &T::m_Floats, &T::m_Names, &T::m_Items );
ASGE_REFLECT( reflect_ser_test::Packed,
    &T::m_Pos, &T::m_Tint, asge::reflection::Field<&T::m_Flat>( asge::game::scene::Inline{} ) );

namespace
{

using asge::formats::toml::TOMLBuilder;
using asge::game::scene::Serializer;
using reflect_ser_test::Sample;

constexpr auto k_Save = [] { return asge::game::scene::SaveContext{}; };
constexpr auto k_Load = [] { return asge::game::scene::LoadContext{}; };

TEST(ReflectSerializerTest, TableNameIsTheUnqualifiedTypeName)
{
    EXPECT_EQ( Serializer<Sample>::kTableName, "Sample" );
}

TEST(ReflectSerializerTest, RoundTripsEveryLeafAndNestedClass)
{
    Sample original;
    original.m_Int = -3; original.m_Byte = 9; original.m_Float = 1.5f; original.m_Dbl = -8.5;
    original.m_Flag = true; original.m_Text = "abc"; original.m_Renamed = 6.0f;
    original.m_Inner.m_A = 4.0f; original.m_Inner.m_B = false;

    TOMLBuilder builder;
    Serializer<Sample>::ToToml( original, builder, k_Save() );
    Sample const back = Serializer<Sample>::FromToml( builder, k_Load() );

    EXPECT_EQ( back.m_Int, -3 );
    EXPECT_EQ( back.m_Byte, 9 );
    EXPECT_FLOAT_EQ( back.m_Float, 1.5f );
    EXPECT_DOUBLE_EQ( back.m_Dbl, -8.5 );
    EXPECT_TRUE( back.m_Flag );
    EXPECT_EQ( back.m_Text, "abc" );
    EXPECT_FLOAT_EQ( back.m_Renamed, 6.0f );
    EXPECT_FLOAT_EQ( back.m_Inner.m_A, 4.0f );
    EXPECT_FALSE( back.m_Inner.m_B );
}

TEST(ReflectSerializerTest, KeyRenamesAndTransientSkips)
{
    TOMLBuilder builder;
    Serializer<Sample>::ToToml( Sample{}, builder, k_Save() );
    auto const dump = builder.ToString();

    EXPECT_NE( dump.find( "Other = 3.0" ), std::string::npos );
    EXPECT_EQ( dump.find( "m_Renamed" ), std::string::npos );
    EXPECT_EQ( dump.find( "m_Runtime" ), std::string::npos );
    EXPECT_NE( dump.find( "[Sample.m_Inner]" ), std::string::npos );
}

TEST(ReflectSerializerTest, MissingKeysKeepTheDefaults)
{
    TOMLBuilder builder;
    builder.Table( "Sample" ).Set( "m_Int", 5 );

    Sample const back = Serializer<Sample>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_Int, 5 );
    EXPECT_EQ( back.m_Byte, 200 );
    EXPECT_EQ( back.m_Text, "hi" );
    EXPECT_FLOAT_EQ( back.m_Renamed, 3.0f );
    EXPECT_EQ( back.m_Runtime, 42 );
    EXPECT_TRUE( back.m_Inner.m_B );
}

TEST(ReflectSerializerTest, FloatReadsAnIntegerValue)
{
    TOMLBuilder builder;
    builder.Table( "Sample" ).Set( "m_Float", 528 );
    EXPECT_FLOAT_EQ( Serializer<Sample>::FromToml( builder, k_Load() ).m_Float, 528.0f );
}

TEST(ReflectSerializerTest, OutOfRangeIntegerKeepsTheDefault)
{
    TOMLBuilder builder;
    builder.Table( "Sample" ).Set( "m_Byte", 300 );
    EXPECT_EQ( Serializer<Sample>::FromToml( builder, k_Load() ).m_Byte, 200 );
}

TEST(ReflectSerializerTest, ConvertedComponentKeepsItsFileLayout)
{
    using asge::game::components::RenderInfo;
    TOMLBuilder builder;
    Serializer<RenderInfo>::ToToml( RenderInfo{ .m_Layer = 3, .m_YSort = true, .m_SortOffsetY = 1.5f },
        builder, k_Save() );

    auto const dump = builder.ToString();
    EXPECT_NE( dump.find( "[RenderInfo]" ), std::string::npos );
    EXPECT_NE( dump.find( "m_Layer = 3" ), std::string::npos );
    EXPECT_NE( dump.find( "m_YSort = true" ), std::string::npos );
    EXPECT_NE( dump.find( "m_SortOffsetY = 1.5" ), std::string::npos );

    RenderInfo const back = Serializer<RenderInfo>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_Layer, 3 );
    EXPECT_TRUE( back.m_YSort );
}

TEST(ReflectSerializerTest, Float2ColorAndInlineKeepTheirLayout)
{
    using reflect_ser_test::Packed;
    Packed original;
    original.m_Pos = { 5.0f, -6.0f };
    original.m_Tint = { 1, 2, 3, 4 };
    original.m_Flat.m_A = 9.0f;

    TOMLBuilder builder;
    Serializer<Packed>::ToToml( original, builder, k_Save() );
    auto const dump = builder.ToString();
    EXPECT_NE( dump.find( "m_PosX = 5.0" ), std::string::npos );
    EXPECT_NE( dump.find( "m_PosY = -6.0" ), std::string::npos );
    EXPECT_NE( dump.find( "m_A = 9.0" ), std::string::npos );
    EXPECT_EQ( dump.find( "m_Flat" ), std::string::npos );

    Packed const back = Serializer<Packed>::FromToml( builder, k_Load() );
    EXPECT_FLOAT_EQ( back.m_Pos.x(), 5.0f );
    EXPECT_FLOAT_EQ( back.m_Pos.y(), -6.0f );
    EXPECT_EQ( back.m_Tint.r, 1 );
    EXPECT_EQ( back.m_Tint.a, 4 );
    EXPECT_FLOAT_EQ( back.m_Flat.m_A, 9.0f );
    EXPECT_TRUE( back.m_Loaded );
}

TEST(ReflectSerializerTest, MissingColorAndFloat2KeepTheDefaults)
{
    using reflect_ser_test::Packed;
    TOMLBuilder builder;
    builder.Table( "Packed" ).Set( "m_PosX", 7.0f );

    Packed const back = Serializer<Packed>::FromToml( builder, k_Load() );
    EXPECT_FLOAT_EQ( back.m_Pos.x(), 7.0f );
    EXPECT_FLOAT_EQ( back.m_Pos.y(), 2.0f );
    EXPECT_EQ( back.m_Tint.g, 20 );
}

TEST(ReflectSerializerTest, TransformKeepsItsFileLayoutAndRequestsPropagation)
{
    using asge::game::components::Transform;
    TOMLBuilder builder;
    Serializer<Transform>::ToToml(
        Transform{ .m_LocalCoordinates = { 1.0f, 2.0f }, .m_LocalScale = { 3.0f, 4.0f }, .m_LocalRotation = 0.5f },
        builder, k_Save() );

    auto const dump = builder.ToString();
    for ( char const* key : { "m_X = 1.0", "m_Y = 2.0", "m_ScaleX = 3.0", "m_ScaleY = 4.0", "m_Rotation = 0.5" } )
        EXPECT_NE( dump.find( key ), std::string::npos ) << key;

    EXPECT_TRUE( Serializer<Transform>::FromToml( builder, k_Load() ).m_Dirty );
}

TEST(ReflectSerializerTest, EnumNamesLookUpBothWays)
{
    using reflect_ser_test::Side;
    namespace refl = asge::reflection;
    EXPECT_EQ( refl::EnumName( Side::Left ), "left" );
    EXPECT_FALSE( refl::EnumName( Side::Hidden ).has_value() );
    EXPECT_EQ( refl::EnumFromName<Side>( "right" ), Side::Right );
    EXPECT_FALSE( refl::EnumFromName<Side>( "nope" ).has_value() );
    EXPECT_EQ( refl::EnumEntries<Side>().size(), 2u );
}

TEST(ReflectSerializerTest, EnumIsSavedByNameAndReadBack)
{
    using reflect_ser_test::Side;
    using reflect_ser_test::Sided;
    TOMLBuilder builder;
    Serializer<Sided>::ToToml( Sided{ .m_Side = Side::Left }, builder, k_Save() );
    EXPECT_NE( builder.ToString().find( "m_Side = \"left\"" ), std::string::npos );
    EXPECT_EQ( Serializer<Sided>::FromToml( builder, k_Load() ).m_Side, Side::Left );
}

TEST(ReflectSerializerTest, UnknownOrMissingEnumNameKeepsTheDefault)
{
    using reflect_ser_test::Side;
    using reflect_ser_test::Sided;
    TOMLBuilder unknown;
    unknown.Table( "Sided" ).Set<std::string>( "m_Side", "sideways" );
    EXPECT_EQ( Serializer<Sided>::FromToml( unknown, k_Load() ).m_Side, Side::Right );

    TOMLBuilder missing;
    missing.Table( "Sided" );
    EXPECT_EQ( Serializer<Sided>::FromToml( missing, k_Load() ).m_Side, Side::Right );
}

TEST(ReflectSerializerTest, UnnamedEnumeratorIsNotWritten)
{
    using reflect_ser_test::Side;
    using reflect_ser_test::Sided;
    TOMLBuilder builder;
    Serializer<Sided>::ToToml( Sided{ .m_Side = Side::Hidden }, builder, k_Save() );
    EXPECT_EQ( builder.ToString().find( "m_Side" ), std::string::npos );
}

TEST(ReflectSerializerTest, UILabelKeepsItsFileLayout)
{
    using asge::game::components::UILabel;
    using asge::game::components::VerticalAlign;
    TOMLBuilder builder;
    UILabel label;
    label.m_Align = asge::str::TextAlign::Right;
    label.m_VerticalAlign = VerticalAlign::Bottom;
    label.m_Color = { 1, 2, 3, 4 };
    Serializer<UILabel>::ToToml( label, builder, k_Save() );

    auto const dump = builder.ToString();
    EXPECT_NE( dump.find( "m_Align = \"right\"" ), std::string::npos );
    EXPECT_NE( dump.find( "m_VerticalAlign = \"bottom\"" ), std::string::npos );
    EXPECT_NE( dump.find( "m_FontColor" ), std::string::npos );

    UILabel const back = Serializer<UILabel>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_Align, asge::str::TextAlign::Right );
    EXPECT_EQ( back.m_VerticalAlign, VerticalAlign::Bottom );
    EXPECT_EQ( back.m_Color.b, 3 );
}

TEST(ReflectSerializerTest, UILabelNoneAlignmentRoundTrips)
{
    using asge::game::components::UILabel;
    TOMLBuilder builder;
    UILabel label;
    label.m_Align = asge::str::TextAlign::None;
    Serializer<UILabel>::ToToml( label, builder, k_Save() );
    EXPECT_EQ( Serializer<UILabel>::FromToml( builder, k_Load() ).m_Align, asge::str::TextAlign::None );
}

TEST(ReflectSerializerTest, OptionalIsASubtableOnlyWhileEngaged)
{
    using reflect_ser_test::Optioned;
    TOMLBuilder none;
    Serializer<Optioned>::ToToml( Optioned{}, none, k_Save() );
    EXPECT_EQ( none.ToString().find( "Maybe" ), std::string::npos );
    EXPECT_FALSE( Serializer<Optioned>::FromToml( none, k_Load() ).m_Maybe.has_value() );

    Optioned engaged;
    engaged.m_Maybe = reflect_ser_test::Inner{ .m_A = 8.0f, .m_B = false };
    TOMLBuilder some;
    Serializer<Optioned>::ToToml( engaged, some, k_Save() );
    EXPECT_NE( some.ToString().find( "[Optioned.Maybe]" ), std::string::npos );

    auto const back = Serializer<Optioned>::FromToml( some, k_Load() ).m_Maybe;
    ASSERT_TRUE( back.has_value() );
    EXPECT_FLOAT_EQ( back->m_A, 8.0f );
    EXPECT_FALSE( back->m_B );
}

TEST(ReflectSerializerTest, AsNumberStoresTheNumberAndOnlyTakesAnEnumerator)
{
    using reflect_ser_test::Optioned;
    using reflect_ser_test::Side;
    TOMLBuilder builder;
    Serializer<Optioned>::ToToml( Optioned{ .m_Number = Side::Right }, builder, k_Save() );
    EXPECT_NE( builder.ToString().find( "m_Number = 1" ), std::string::npos );
    EXPECT_EQ( Serializer<Optioned>::FromToml( builder, k_Load() ).m_Number, Side::Right );

    TOMLBuilder outOfRange;
    outOfRange.Table( "Optioned" ).Set( "m_Number", 9 );
    EXPECT_EQ( Serializer<Optioned>::FromToml( outOfRange, k_Load() ).m_Number, Side::Left );
}

TEST(ReflectSerializerTest, SpriteKeepsItsFileLayout)
{
    using asge::game::components::Sprite;
    using asge::game::components::SliceBorders;
    Sprite sprite;
    sprite.m_VirtualPath = "a/b.png";
    sprite.m_BlendMode = asge::video::BlendMode::Additive;
    sprite.m_SourceRect = asge::math::Rect{ 1.0f, 2.0f, 3.0f, 4.0f };
    sprite.m_Slice = SliceBorders{ 5.0f, 6.0f, 7.0f, 8.0f };

    TOMLBuilder builder;
    Serializer<Sprite>::ToToml( sprite, builder, k_Save() );
    auto const dump = builder.ToString();
    for ( char const* key : { "m_BlendMode = 2", "[Sprite.SourceRect]", "w = 3.0", "[Sprite.Slice]", "b = 8.0" } )
        EXPECT_NE( dump.find( key ), std::string::npos ) << key;

    Sprite const back = Serializer<Sprite>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_BlendMode, asge::video::BlendMode::Additive );
    ASSERT_TRUE( back.m_SourceRect.has_value() );
    EXPECT_FLOAT_EQ( back.m_SourceRect->m_Height, 4.0f );
    ASSERT_TRUE( back.m_Slice.has_value() );
    EXPECT_FLOAT_EQ( back.m_Slice->m_Left, 5.0f );
}

TEST(ReflectSerializerTest, ListsRoundTripAsArraysAndArrayTables)
{
    using reflect_ser_test::Listed;
    Listed original;
    original.m_Points = { { 1.0f, 2.0f }, { 3.0f, 4.0f } };
    original.m_Floats = { 0.5f, 1.5f, 2.5f };
    original.m_Names = { "a", "b" };
    original.m_Items = { { .m_A = 7.0f, .m_B = false }, { .m_A = 8.0f, .m_B = true } };

    TOMLBuilder builder;
    Serializer<Listed>::ToToml( original, builder, k_Save() );
    auto const dump = builder.ToString();
    EXPECT_NE( dump.find( "m_PointX" ), std::string::npos );
    EXPECT_NE( dump.find( "m_PointY" ), std::string::npos );

    auto const parsed = asge::formats::toml::Parse( dump );
    ASSERT_TRUE( parsed.IsOk() );
    for ( auto const& source : { asge::formats::toml::TOMLTableView( parsed.Value() ), static_cast<asge::formats::toml::TOMLTableView>( builder ) } )
    {
        Listed const back = Serializer<Listed>::FromToml( source, k_Load() );
        ASSERT_EQ( back.m_Points.size(), 2u );
        EXPECT_FLOAT_EQ( back.m_Points[1].y(), 4.0f );
        EXPECT_EQ( back.m_Floats, original.m_Floats );
        EXPECT_EQ( back.m_Names, original.m_Names );
        ASSERT_EQ( back.m_Items.size(), 2u );
        EXPECT_FLOAT_EQ( back.m_Items[1].m_A, 8.0f );
        EXPECT_FALSE( back.m_Items[0].m_B );
    }
}

TEST(ReflectSerializerTest, MissingOrEmptyListKeepsTheDefault)
{
    using reflect_ser_test::Listed;
    TOMLBuilder builder;
    Serializer<Listed>::ToToml( Listed{ .m_Floats = {} }, builder, k_Save() );

    Listed const back = Serializer<Listed>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_Floats, std::vector<float>{ 9.0f } );
    EXPECT_TRUE( back.m_Points.empty() );
    EXPECT_TRUE( back.m_Items.empty() );
}

TEST(ReflectSerializerTest, MismatchedWaypointArraysUseTheShorterOne)
{
    using asge::game::components::Path;
    TOMLBuilder builder;
    auto table = builder.Table( "Path" );
    table.SetArray( "m_WaypointX", std::vector<float>{ 1.0f, 2.0f, 3.0f } );
    table.SetArray( "m_WaypointY", std::vector<float>{ 4.0f, 5.0f } );

    EXPECT_EQ( Serializer<Path>::FromToml( builder, k_Load() ).m_Waypoints.size(), 2u );
}

TEST(ReflectSerializerTest, PathKeepsItsFileLayout)
{
    using asge::game::components::Path;
    Path path;
    path.m_Waypoints = { { 1.0f, 2.0f }, { 3.0f, 4.0f } };
    path.m_Resolution = 16;
    path.m_Loop = true;

    TOMLBuilder builder;
    Serializer<Path>::ToToml( path, builder, k_Save() );
    auto const dump = builder.ToString();
    for ( char const* key : { "[Path]", "m_WaypointX", "m_WaypointY", "m_Loop = true", "m_Linear = false", "m_Resolution = 16" } )
        EXPECT_NE( dump.find( key ), std::string::npos ) << key;

    Path const back = Serializer<Path>::FromToml( builder, k_Load() );
    EXPECT_EQ( back.m_Waypoints.size(), 2u );
    EXPECT_EQ( back.m_Resolution, 16u );
    EXPECT_TRUE( back.m_Loop );
}

}
