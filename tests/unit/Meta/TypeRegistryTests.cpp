#include <gtest/gtest.h>

#include <string>

#include <ASGE/Core/Meta/Reflection/TypeRegistry.hpp>

namespace reflect_test
{

struct Root { int m_Id { 7 }; };
struct Mid : Root { float m_Speed { 2.f }; };
struct Tag { bool m_On { true }; };
struct Leaf : Mid, Tag { std::string m_Name { "leaf" }; };
struct Empty {};
struct Plain { int m_A{}; };
struct Child : Plain { int m_B{}; };
struct Alias { char const* m_Name; };
struct Marker {};
struct Mixed { int m_A{}; int m_B{}; int m_C{}; };
struct Ranged { float m_Speed{}; int m_Level{}; };

}

ASGE_REFLECT( reflect_test::Ranged, Field<&T::m_Speed>( Range<float>{ 0.f, 10.f } ),
              Field<&T::m_Level>( Range<int>{ 1, 99 } ) );
ASGE_REFLECT( reflect_test::Mixed, &T::m_A, Field<&T::m_B>( reflect_test::Alias{ "b" } ),
              Field<&T::m_C>( reflect_test::Marker{}, Hidden{} ) );
ASGE_REFLECT( reflect_test::Plain, &T::m_A );
ASGE_REFLECT_DERIVED( reflect_test::Child, reflect_test::Plain, &T::m_B );

namespace asge::reflection
{

using namespace reflect_test;

template<> struct Reflect<Root>
{
    using has_reflect = void;
    static constexpr auto k_Fields = std::make_tuple( &Root::m_Id );
};
template<> struct Reflect<Mid>
{
    using has_reflect = void;
    using Parents = Root;
    static constexpr auto k_Fields = std::make_tuple( &Mid::m_Speed );
};
template<> struct Reflect<Tag>
{
    using has_reflect = void;
    static constexpr auto k_Fields = std::make_tuple( &Tag::m_On );
};
template<> struct Reflect<Leaf>
{
    using has_reflect = void;
    using Parents = std::tuple<Mid, Tag>;
    static constexpr auto k_Fields = std::make_tuple( &Leaf::m_Name );
};
template<> struct Reflect<Empty> { using has_reflect = void; };

}

namespace
{

using namespace asge::reflection;
using namespace reflect_test;
using asge::errors::ReflectionError;
using asge::rtti::TypeIdOf;

// ─── TypeInfo ─────────────────────────────────────────

TEST(TypeInfoTest, MakeTypeInfo_ListsOwnThenInheritedFields)
{
    auto const info = MakeTypeInfo<Leaf>();
    EXPECT_EQ( info.m_Name, "reflect_test::Leaf" );
    ASSERT_EQ( info.FieldCount(), 4u );
    EXPECT_EQ( info.FieldAt( 0 ).m_Info->Name(), "m_Name" );
    EXPECT_FALSE( info.FieldAt( 4 ) );
}

TEST(TypeInfoTest, Fields_CarryTheirAttributes)
{
    auto const info = MakeTypeInfo<Mixed>();
    ASSERT_EQ( info.FieldCount(), 3u );
    EXPECT_FALSE( info.FieldAt( 0 ).m_Info->Has<Hidden>() );
    ASSERT_NE( info.FieldAt( 1 ).m_Info->Attribute<Alias>(), nullptr );
    EXPECT_STREQ( info.FieldAt( 1 ).m_Info->Attribute<Alias>()->m_Name, "b" );
    EXPECT_FALSE( info.FieldAt( 1 ).m_Info->Has<Marker>() );
    EXPECT_TRUE( info.FieldAt( 2 ).m_Info->Has<Marker>() );
    EXPECT_TRUE( info.FieldAt( 2 ).m_Info->Has<Hidden>() );
}

TEST(TypeInfoTest, Fields_CarryTheirRanges)
{
    auto const info = MakeTypeInfo<Ranged>();
    auto const* speed = info.FieldAt( 0 ).m_Info->Attribute<Range<float>>();
    auto const* level = info.FieldAt( 1 ).m_Info->Attribute<Range<int>>();
    ASSERT_TRUE( speed && level );
    EXPECT_FLOAT_EQ( speed->m_Max, 10.f );
    EXPECT_EQ( level->m_Min, 1 );
    EXPECT_EQ( info.FieldAt( 0 ).m_Info->Attribute<Range<int>>(), nullptr );
}

TEST(TypeInfoTest, MakeTypeInfo_TypeWithoutFieldsIsEmpty)
{
    EXPECT_EQ( MakeTypeInfo<Empty>().FieldCount(), 0u );
}

TEST(TypeInfoTest, IsA_SelfAndAncestorsOnly)
{
    auto const info = MakeTypeInfo<Leaf>();
    EXPECT_TRUE( info.IsA( TypeIdOf<Leaf>() ) );
    EXPECT_TRUE( info.IsA( TypeIdOf<Root>() ) );
    EXPECT_TRUE( info.IsA( TypeIdOf<Tag>() ) );
    EXPECT_FALSE( info.IsA( TypeIdOf<Empty>() ) );
    EXPECT_FALSE( MakeTypeInfo<Root>().IsA( TypeIdOf<Leaf>() ) );
}

// ─── ASGE_REFLECT ─────────────────────────────────────

TEST(TypeInfoTest, ReflectMacro_ListsFieldsAndBase)
{
    auto const info = MakeTypeInfo<Child>();
    ASSERT_EQ( info.FieldCount(), 2u );
    EXPECT_TRUE( info.GetField( "m_A" ) );
    EXPECT_TRUE( info.GetField( "m_B" ) );
    EXPECT_TRUE( info.IsA( TypeIdOf<Plain>() ) );
}

// ─── FieldRef ─────────────────────────────────────────

TEST(TypeInfoTest, GetField_InheritedFieldsReadThroughUpcast)
{
    auto const info = MakeTypeInfo<Leaf>();
    Leaf leaf;
    auto const ref = MakeRef( leaf );

    auto id = info.GetField( "m_Id" ).Get<int>( ref );
    auto on = info.GetField( "m_On" ).Get<bool>( ref );
    ASSERT_TRUE( id.IsOk() );
    ASSERT_TRUE( on.IsOk() );
    EXPECT_EQ( id.Value(), &leaf.m_Id );
    EXPECT_EQ( on.Value(), &leaf.m_On );
}

TEST(TypeInfoTest, GetField_UnknownNameIsEmpty)
{
    EXPECT_FALSE( MakeTypeInfo<Leaf>().GetField( "nope" ) );
}

TEST(TypeInfoTest, Set_WritesOnlyOnMatchingTypes)
{
    auto const field = MakeTypeInfo<Leaf>().GetField( "m_Id" );
    Leaf leaf;
    Root root;

    EXPECT_TRUE( field.Set<int>( MakeRef( leaf ), 3 ) );
    EXPECT_EQ( leaf.m_Id, 3 );
    EXPECT_EQ( field.Set<float>( MakeRef( leaf ), 1.f ).Code(),
        make_error_code( ReflectionError::WrongFieldType ) );
    EXPECT_EQ( field.Set<int>( MakeRef( root ), 1 ).Code(),
        make_error_code( ReflectionError::WrongObjectType ) );
}

// ─── Construct / Destroy ──────────────────────────────

TEST(TypeInfoTest, Construct_DefaultConstructsAndDestroys)
{
    auto const info = MakeTypeInfo<Leaf>();
    ObjectRef const obj = info.Construct();

    auto name = info.GetField( "m_Name" ).Get<std::string>( obj );
    ASSERT_TRUE( name.IsOk() );
    EXPECT_EQ( *name.Value(), "leaf" );
    EXPECT_TRUE( info.Destroy( obj ) );
}

TEST(TypeInfoTest, Destroy_RejectsNullAndForeignObjects)
{
    auto const info = MakeTypeInfo<Leaf>();
    Root root;

    EXPECT_EQ( info.Destroy( { nullptr, TypeIdOf<Leaf>() } ).Code(),
        make_error_code( ReflectionError::NullObject ) );
    EXPECT_EQ( info.Destroy( MakeRef( root ) ).Code(),
        make_error_code( ReflectionError::WrongObjectType ) );
}

// ─── TypeRegistry ─────────────────────────────────────

TEST(TypeRegistryTest, Register_FindByNameAndId)
{
    TypeRegistry registry;
    auto result = registry.Register<Leaf>();
    ASSERT_TRUE( result.IsOk() );
    auto const* info = result.Value();

    EXPECT_EQ( registry.Find( "reflect_test::Leaf" ), info );
    EXPECT_EQ( registry.Find( TypeIdOf<Leaf>() ), info );
    EXPECT_EQ( registry.Register<Leaf>().Value(), info );
    EXPECT_EQ( registry.Find( "missing" ), nullptr );
}

TEST(TypeRegistryTest, RegisterType_ConflictingNameOrIdFails)
{
    TypeRegistry registry;
    ASSERT_TRUE( registry.Register<Root>() );

    auto sameName = MakeTypeInfo<Root>();
    sameName.m_TypeId = 1;
    auto sameId = MakeTypeInfo<Root>();
    sameId.m_Name = "Other";

    EXPECT_EQ( registry.RegisterType( sameName ).Code(),
        make_error_code( ReflectionError::TypeNameTaken ) );
    EXPECT_EQ( registry.RegisterType( sameId ).Code(),
        make_error_code( ReflectionError::TypeIdCollision ) );
}

TEST(TypeRegistryTest, RegisterAll_RegistersEveryTypeOfTheList)
{
    TypeRegistry registry;
    ASSERT_TRUE( ( registry.RegisterAll<std::tuple<reflect_test::Plain, reflect_test::Child>>() ) );
    EXPECT_NE( registry.Find( asge::rtti::TypeIdOf<reflect_test::Child>() ), nullptr );
    EXPECT_TRUE( registry.RegisterAll<std::tuple<>>() );
}

TEST(TypeRegistryTest, UnregisterType_RemovesOnce)
{
    TypeRegistry registry;
    registry.Register<Root>();

    EXPECT_TRUE( registry.UnregisterType( TypeIdOf<Root>() ) );
    EXPECT_FALSE( registry.UnregisterType( TypeIdOf<Root>() ) );
    EXPECT_EQ( registry.Find( "reflect_test::Root" ), nullptr );
}

// ─── RecordingRegistry ────────────────────────────────

TEST(TypeRegistryTest, Recording_TracksOnlyNewTypes)
{
    TypeRegistry registry;
    registry.Register<Root>();
    RecordingRegistry recorder( registry );
    recorder.Register<Root>();
    recorder.Register<Tag>();

    ASSERT_EQ( recorder.Added().size(), 1u );
    EXPECT_EQ( recorder.Added().front(), TypeIdOf<Tag>() );
}

} // namespace
