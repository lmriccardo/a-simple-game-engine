#include <gtest/gtest.h>

#include <ASGE/Core/Meta/RTTI/TypeInfo.hpp>

namespace
{

using namespace asge::rtti;

struct A {};
struct B {};
struct EmptyTagA {};
struct EmptyTagB {};

// ─── TypeIdOf ─────────────────────────────────────────

TEST(TypeInfoTest, TypeIdOf_SameTypeIsStable)
{
    EXPECT_EQ( TypeIdOf<A>(), TypeIdOf<A>() );
}

TEST(TypeInfoTest, TypeIdOf_DistinctTypesDiffer)
{
    EXPECT_NE( TypeIdOf<A>(), TypeIdOf<B>() );
    EXPECT_NE( TypeIdOf<int>(), TypeIdOf<float>() );
    EXPECT_NE( TypeIdOf<EmptyTagA>(), TypeIdOf<EmptyTagB>() );
}

TEST(TypeInfoTest, TypeIdOf_CvQualifiedIsDistinct)
{
    EXPECT_NE( TypeIdOf<int>(), TypeIdOf<int const>() );
}

// ─── TypeIndexOf ──────────────────────────────────────

TEST(TypeInfoTest, TypeIndexOf_SameTypeIsStable)
{
    EXPECT_EQ( TypeIndexOf<A>(), TypeIndexOf<A>() );
}

TEST(TypeInfoTest, TypeIndexOf_DistinctTypesDiffer)
{
    EXPECT_NE( TypeIndexOf<A>(), TypeIndexOf<B>() );
    EXPECT_NE( TypeIndexOf<int>(), TypeIndexOf<double>() );
}

TEST(TypeInfoTest, TypeIndexOf_NewTypeGetsNextIndex)
{
    struct Fresh1 {};
    struct Fresh2 {};
    auto const first = TypeIndexOf<Fresh1>();
    EXPECT_EQ( TypeIndexOf<Fresh2>(), first + 1 );
}

// ─── GetDemangledName ─────────────────────────────────

TEST(TypeInfoTest, GetDemangledName_ContainsTypeName)
{
    EXPECT_NE( GetDemangledName<A>().find( "A" ), std::string::npos );
    EXPECT_NE( GetDemangledName<int>().find( "int" ), std::string::npos );
}

} // namespace
