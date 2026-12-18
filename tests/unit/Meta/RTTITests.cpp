#include <gtest/gtest.h>

#include <ASGE/Core/Meta/RTTI/RTTI.hpp>

namespace rtti_test
{
struct A { int m_Value; };
struct B {};
}

namespace
{

using namespace asge::rtti;
using rtti_test::A;
using rtti_test::B;

// ─── TypeName / MemberName ────────────────────────────

TEST(RTTITest, TypeName_IsQualifiedWithoutKeyword)
{
    EXPECT_EQ( TypeName<A>(), "rtti_test::A" );
    EXPECT_EQ( TypeName<int>(), "int" );
}

TEST(RTTITest, MemberName_IsBareMemberName)
{
    EXPECT_EQ( MemberName<&A::m_Value>(), "m_Value" );
}

// ─── TypeIdOf ─────────────────────────────────────────

TEST(RTTITest, TypeIdOf_DistinctTypesDiffer)
{
    static_assert( TypeIdOf<A>() == Fnv1a( "rtti_test::A" ) );
    EXPECT_NE( TypeIdOf<A>(), TypeIdOf<B>() );
    EXPECT_NE( TypeIdOf<int>(), TypeIdOf<float>() );
}

TEST(RTTITest, TypeIdOf_IgnoresCv)
{
    EXPECT_EQ( TypeIdOf<int>(), TypeIdOf<int const volatile>() );
}

TEST(RTTITest, TypeIdOf_PointerDiffersFromObject)
{
    EXPECT_NE( TypeIdOf<A>(), TypeIdOf<A*>() );
}

// ─── TypeIndexOf ──────────────────────────────────────

TEST(RTTITest, TypeIndexOf_SameTypeIsStable)
{
    EXPECT_EQ( TypeIndexOf<A>(), TypeIndexOf<A>() );
}

TEST(RTTITest, TypeIndexOf_NewTypeGetsNextIndex)
{
    struct Fresh1 {};
    struct Fresh2 {};
    auto const first = TypeIndexOf<Fresh1>();
    EXPECT_EQ( TypeIndexOf<Fresh2>(), first + 1 );
}

} // namespace
