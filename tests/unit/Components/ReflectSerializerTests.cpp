#include <ASGE/Game/Components.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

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

}
