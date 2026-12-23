#include <ASGE/Core/Math/LinearAlgebra/Broadcast.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>

#include <gtest/gtest.h>

#include <type_traits>

namespace
{

using namespace asge::math;

TEST(Broadcast, AddsAndSubtractsAScalarOnEitherSide)
{
    constexpr VecN<2, int> v{1, 5};

    static_assert(v + 2 == VecN<2, int>{3, 7});
    static_assert(2 + v == VecN<2, int>{3, 7});
    static_assert(v - 2 == VecN<2, int>{-1, 3});
    static_assert(10 - v == VecN<2, int>{9, 5});
}

TEST(Broadcast, CompoundScalarOperatorsMutateInPlace)
{
    Int2 v{1, 5};

    v += 3;
    EXPECT_EQ(v, (Int2{4, 8}));

    v -= 1;
    EXPECT_EQ(v, (Int2{3, 7}));
}

TEST(Broadcast, KeepsTheDerivedTypeAndUsesTheCommonElementType)
{
    const Int2 v{1, 2};

    const auto result = v + 0.5f;

    static_assert(std::is_same_v<std::remove_const_t<decltype(result)>, Float2>);
    EXPECT_FLOAT_EQ(result.x(), 1.5f);
    EXPECT_FLOAT_EQ(result.y(), 2.5f);
}

TEST(Broadcast, MinAndMaxTakeAScalarOrAVector)
{
    const Int2 v{-4, 9};

    EXPECT_EQ(Min(v, 0), (Int2{-4, 0}));
    EXPECT_EQ(Max(v, 0), (Int2{0, 9}));
    EXPECT_EQ(Max(v, Int2{2, 3}), (Int2{2, 9}));
}

TEST(Broadcast, ClampMixesScalarAndVectorBounds)
{
    const Int2 v{-4, 9};

    EXPECT_EQ(Clamp(v, 0, 5), (Int2{0, 5}));
    EXPECT_EQ(Clamp(v, 0, Int2{3, 7}), (Int2{0, 7}));
}

TEST(Broadcast, AppliesACustomFunctionPerComponent)
{
    const Int2 v{2, 3};

    const auto result = Broadcast([](int a, int b, int c) { return a * b + c; }, v, v, 1);

    EXPECT_EQ(result, (Int2{5, 10}));
}

}
