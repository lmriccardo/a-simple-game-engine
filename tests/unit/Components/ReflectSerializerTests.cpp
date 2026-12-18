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

}

ASGE_REFLECT( reflect_ser_test::Inner, &T::m_A, &T::m_B );
ASGE_REFLECT( reflect_ser_test::Sample,
    &T::m_Int, &T::m_Byte, &T::m_Float, &T::m_Dbl, &T::m_Flag, &T::m_Text,
    asge::reflection::Field<&T::m_Renamed>( asge::game::scene::Key{ "Other" } ),
    asge::reflection::Field<&T::m_Runtime>( asge::game::scene::Transient{} ),
    &T::m_Inner );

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

}
