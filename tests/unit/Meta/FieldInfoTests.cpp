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
    int const   m_Level  = 7;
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

TEST_F(FieldInfoTest, Make_ConstMemberStripsConst)
{
    EXPECT_EQ( FieldInfo::Make<&Player::m_Level>( "level" ).Type(), TypeIdOf<int>() );
}

TEST_F(FieldInfoTest, Make_OwnerIsDeclaringClass)
{
    auto field = FieldInfo::Make<&Player::m_Health>( "health" );
    EXPECT_EQ( field.OwnerType(), TypeIdOf<Player>() );
    EXPECT_NE( field.OwnerType(), TypeIdOf<Enemy>() );
}

TEST_F(FieldInfoTest, Make_InheritedMemberIsOwnedByBase)
{
    auto field = FieldInfo::Make<&Derived::m_Id>( "id" );
    EXPECT_EQ( field.OwnerType(), TypeIdOf<Base>() );
}

// ─── Get (untyped) ────────────────────────────────────

TEST_F(FieldInfoTest, GetUntyped_PointsIntoObject)
{
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get( m_Player );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), &m_Player.m_Health );
}

TEST_F(FieldInfoTest, GetUntyped_WrongClassReturnsWrongOwnerError)
{
    Enemy enemy;
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get( enemy );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_WrongOwner ) );
}

TEST_F(FieldInfoTest, GetUntyped_PointerInsteadOfObjectReturnsWrongOwnerError)
{
    Player const* ptr = &m_Player;
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get( ptr );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_WrongOwner ) );
}

// ─── Get<T> (typed) ───────────────────────────────────

TEST_F(FieldInfoTest, GetTyped_MatchingTypeReturnsValue)
{
    auto result = FieldInfo::Make<&Player::m_Name>( "name" ).Get<std::string>( m_Player );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), "hero" );
}

TEST_F(FieldInfoTest, GetTyped_ReflectsCurrentValue)
{
    auto field = FieldInfo::Make<&Player::m_Health>( "health" );
    m_Player.m_Health = 42;

    auto result = field.Get<int>( m_Player );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), 42 );
}

TEST_F(FieldInfoTest, GetTyped_CvRefQualifiedTypeIsAccepted)
{
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get<int const&>( m_Player );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), 100 );
}

TEST_F(FieldInfoTest, GetTyped_ConstMemberReadsAsPlainType)
{
    auto result = FieldInfo::Make<&Player::m_Level>( "level" ).Get<int>( m_Player );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), 7 );
}

TEST_F(FieldInfoTest, GetTyped_WrongTypeReturnsNoMatchingTypeError)
{
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get<float>( m_Player );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_NoMatchingType ) );
}

TEST_F(FieldInfoTest, GetTyped_WrongClassReturnsWrongOwnerError)
{
    Enemy enemy;
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get<int>( enemy );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_WrongOwner ) );
}

TEST_F(FieldInfoTest, GetTyped_TypeCheckedBeforeOwner)
{
    Enemy enemy;
    auto result = FieldInfo::Make<&Player::m_Health>( "health" ).Get<float>( enemy );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_NoMatchingType ) );
}

// ─── Inheritance limits ───────────────────────────────

TEST_F(FieldInfoTest, Get_DerivedObjectReturnsWrongOwnerError)
{
    Derived derived;
    auto result = FieldInfo::Make<&Base::m_Id>( "id" ).Get<int>( derived );
    ASSERT_FALSE( result.IsOk() );
    EXPECT_EQ( result.Code(), make_error_code( ReflectionError::FieldInfo_WrongOwner ) );
}

TEST_F(FieldInfoTest, Get_DerivedObjectPassedAsBaseSucceeds)
{
    Derived derived;
    auto result = FieldInfo::Make<&Base::m_Id>( "id" ).Get<int>( static_cast<Base const&>( derived ) );
    ASSERT_TRUE( result.IsOk() );
    EXPECT_EQ( result.Value(), 1 );
}

// ─── Heterogeneous storage ────────────────────────────

TEST_F(FieldInfoTest, Vector_HoldsFieldsOfDifferentClasses)
{
    Enemy enemy;
    std::vector<FieldInfo> fields{
        FieldInfo::Make<&Player::m_Health>( "health" ),
        FieldInfo::Make<&Enemy::m_Health>( "health" ),
    };

    auto playerHealth = fields[0].Get<int>( m_Player );
    auto enemyHealth  = fields[1].Get<int>( enemy );
    ASSERT_TRUE( playerHealth.IsOk() );
    ASSERT_TRUE( enemyHealth.IsOk() );
    EXPECT_EQ( playerHealth.Value(), 100 );
    EXPECT_EQ( enemyHealth.Value(), 30 );
}

} // namespace
