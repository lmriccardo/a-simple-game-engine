#include <gtest/gtest.h>

#include <string>
#include <vector>

#include <ASGE/Core/Meta/Reflection/FieldInfo.hpp>

namespace
{

using namespace asge::reflection;
using asge::errors::ReflectionError;
using asge::rtti::TypeIdOf;

struct Player
{
    int         m_Health = 100;
    float       m_Speed  = 2.5f;
    std::string m_Name   = "hero";
};

struct Enemy { int m_Health = 30; };

struct Note   { int m_V; };
struct Absent {};

struct Base    { int m_Id = 1; };
struct Derived : Base { int m_Extra = 2; };

class FieldInfoTest : public ::testing::Test
{
protected:
    Player m_Player;
};

// ─── Make / metadata ──────────────────────────────────

TEST_F(FieldInfoTest, Make_NameIsRegisteredName)
{
    auto field = FieldInfo::Make<&Player::m_Health>( "health" );
    EXPECT_EQ( field.Name(), "health" );
}

TEST_F(FieldInfoTest, Make_TypeMatchesMemberType)
{
    EXPECT_EQ( FieldInfo::Make<&Player::m_Health>( "health" ).Type(), TypeIdOf<int>() );
    EXPECT_EQ( FieldInfo::Make<&Player::m_Speed>( "speed" ).Type(), TypeIdOf<float>() );
}

TEST_F(FieldInfoTest, Make_OwnerIsDeclaringClass)
{
    auto field = FieldInfo::Make<&Player::m_Health>( "health" );
    EXPECT_EQ( field.Owner(), TypeIdOf<Player>() );
    EXPECT_NE( field.Owner(), TypeIdOf<Enemy>() );
}

TEST_F(FieldInfoTest, Make_InheritedMemberIsOwnedByBase)
{
    auto field = FieldInfo::Make<&Derived::m_Id>( "id" );
    EXPECT_EQ( field.Owner(), TypeIdOf<Base>() );
}

TEST_F(FieldInfoTest, Make_WithoutNameUsesMemberName)
{
    EXPECT_EQ( FieldInfo::Make<&Player::m_Health>().Name(), "m_Health" );
}

TEST_F(FieldInfoTest, Make_SizeMatchesMemberSize)
{
    EXPECT_EQ( FieldInfo::Make<&Player::m_Name>().Size(), sizeof( std::string ) );
}

TEST_F(FieldInfoTest, Attribute_FindsByTypeAndIsNullWhenMissing)
{
    static constexpr Note note{ 5 };
    static constexpr AttrEntry entries[] = { { TypeIdOf<Note>(), &note } };
    auto const field = FieldInfo::Make<&Player::m_Health>( entries );

    ASSERT_NE( field.Attribute<Note>(), nullptr );
    EXPECT_EQ( field.Attribute<Note>()->m_V, 5 );
    EXPECT_EQ( field.Attribute<Absent>(), nullptr );
    EXPECT_TRUE( field.Has<Note>() );
    EXPECT_EQ( field.Name(), "m_Health" );
}

static_assert( k_AttributeFits<Range<float>, float> );
static_assert( !k_AttributeFits<Range<float>, double> );
static_assert( !k_AttributeFits<Range<float>, bool> );
static_assert( !k_AttributeFits<Range<int>, std::string> );
static_assert( k_AttributeFits<Hidden, std::string> );

TEST_F(FieldInfoTest, Range_IsReadBackWithItsBounds)
{
    static constexpr Range<float> range{ 0.f, 10.f };
    static constexpr AttrEntry entries[] = { { TypeIdOf<Range<float>>(), &range } };
    auto const field = FieldInfo::Make<&Player::m_Speed>( entries );

    ASSERT_NE( field.Attribute<Range<float>>(), nullptr );
    EXPECT_FLOAT_EQ( field.Attribute<Range<float>>()->m_Max, 10.f );
    EXPECT_EQ( field.Attribute<Range<int>>(), nullptr );
}

TEST_F(FieldInfoTest, Make_WithoutAttributesHasNone)
{
    EXPECT_FALSE( FieldInfo::Make<&Player::m_Speed>().Has<Note>() );
}

// ─── Address ──────────────────────────────────────────

// Asserts that inResult failed with inError
template<typename R>
void ExpectError( R const& inResult, ReflectionError inError )
{
    ASSERT_FALSE( inResult.IsOk() );
    EXPECT_EQ( inResult.Code(), make_error_code( inError ) );
}

TEST_F(FieldInfoTest, Address_PointsIntoObject)
{
    auto result = FieldInfo::Make<&Player::m_Health>().Address( MakeRef( m_Player ) );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), &m_Player.m_Health );
}

TEST_F(FieldInfoTest, Address_NullObjectReturnsNullObjectError)
{
    ConstObjectRef const null{ nullptr, TypeIdOf<Player>() };
    ExpectError( FieldInfo::Make<&Player::m_Health>().Address( null ), ReflectionError::NullObject );
}

TEST_F(FieldInfoTest, Address_WrongClassReturnsWrongObjectTypeError)
{
    Enemy enemy;
    ExpectError( FieldInfo::Make<&Player::m_Health>().Address( MakeRef( enemy ) ),
        ReflectionError::WrongObjectType );
}

TEST_F(FieldInfoTest, Address_DerivedObjectMustBePassedAsBase)
{
    Derived derived;
    auto const field = FieldInfo::Make<&Base::m_Id>();
    ExpectError( field.Address( MakeRef( derived ) ), ReflectionError::WrongObjectType );
    EXPECT_TRUE( field.Address( MakeRef( static_cast<Base&>( derived ) ) ) );
}

// ─── FieldRef ─────────────────────────────────────────

TEST_F(FieldInfoTest, FieldRef_EmptyReturnsEmptyFieldError)
{
    FieldRef const ref;
    EXPECT_FALSE( ref );
    ExpectError( ref.Get<int>( MakeRef( m_Player ) ), ReflectionError::EmptyField );
}

TEST_F(FieldInfoTest, FieldRef_Get_EachMismatchHasItsOwnError)
{
    auto const field = FieldInfo::Make<&Player::m_Health>();
    FieldRef const ref{ &field, TypeIdOf<Player>() };
    Enemy enemy;

    ExpectError( ref.Get<int>( ObjectRef{ nullptr, TypeIdOf<Player>() } ), ReflectionError::NullObject );
    ExpectError( ref.Get<int>( MakeRef( enemy ) ), ReflectionError::WrongObjectType );
    ExpectError( ref.Get<float>( MakeRef( m_Player ) ), ReflectionError::WrongFieldType );
}

TEST_F(FieldInfoTest, FieldRef_ConstObjectIsReadable)
{
    auto const field = FieldInfo::Make<&Player::m_Health>();
    FieldRef const ref{ &field, TypeIdOf<Player>() };
    Player const& player = m_Player;

    auto result = ref.Get<int>( MakeRef( player ) );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), &m_Player.m_Health );
}

} // namespace
