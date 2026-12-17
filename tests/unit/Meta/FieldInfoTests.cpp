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

// ─── AllFieldInfoMatchOwner ───────────────────────────

TEST_F(FieldInfoTest, AllFieldInfoMatchOwner_RejectsForeignField)
{
    std::vector<FieldInfo> fields{ FieldInfo::Make<&Player::m_Health>() };
    EXPECT_TRUE( AllFieldInfoMatchOwner<Player>( fields ) );
    fields.push_back( FieldInfo::Make<&Enemy::m_Health>() );
    EXPECT_FALSE( AllFieldInfoMatchOwner<Player>( fields ) );
}

} // namespace
